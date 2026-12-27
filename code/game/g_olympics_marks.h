#ifndef G_OLYMPICS_MARKS_H
#define G_OLYMPICS_MARKS_H

// Olympics: small pure rules shared by the game and the records regression
// test (tests/olympics_records_regression.c). Include after g_local.h.

// cl_guid: the per-install hash an ioq3 client sends, 32 hex digits. A player
// with no Steam id is keyed by its first 16 digits, in a store of its own.
#define OLY_GUID_LEN 32

// The id of a valid cl_guid, or 0 when it is missing or malformed.
static ID_INLINE uint64_t OLY_GuidId(const char *guid) {
    uint64_t id = 0;
    int i;

    if (!guid) {
        return 0;
    }
    for (i = 0; i < OLY_GUID_LEN; i++) {
        char c = guid[i];
        int v;

        if (c >= '0' && c <= '9') {
            v = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            v = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            v = c - 'A' + 10;
        } else {
            return 0;  // not hex, or too short
        }
        if (i < 16) {
            id = (id << 4) | (uint64_t)v;
        }
    }
    if (guid[OLY_GUID_LEN]) {
        return 0;  // too long
    }
    return id;
}

// A mark as it is shown: cut to the event's decimals (marks are thousandths).
static ID_INLINE int OLY_ShownScore(int score, int decimals) {
    int step = decimals >= 3 ? 1 : decimals == 2 ? 10 : decimals == 1 ? 100 : 1000;

    return score - score % step;
}

// The difference between a mark and a personal best as shown, "+0.32" or
// "-1.250": the shown values subtracted, so the numbers on screen add up.
static ID_INLINE void OLY_FormatDelta(int score, int pb, int decimals, char *out, int size) {
    int d = OLY_ShownScore(score, decimals) - OLY_ShownScore(pb, decimals);
    char sign = d < 0 ? '-' : '+';

    if (d < 0) {
        d = -d;
    }
    if (decimals <= 0) {
        Com_sprintf(out, size, "%c%d", sign, d / 1000);
    } else if (decimals == 1) {
        Com_sprintf(out, size, "%c%d.%01d", sign, d / 1000, (d % 1000) / 100);
    } else if (decimals == 2) {
        Com_sprintf(out, size, "%c%d.%02d", sign, d / 1000, (d % 1000) / 10);
    } else {
        Com_sprintf(out, size, "%c%d.%03d", sign, d / 1000, d % 1000);
    }
}

// Elimination: over when nobody is left, or when one is left of a field that
// started with two or more. A player who started alone plays on until they
// fall or the time runs out.
static ID_INLINE qboolean OLY_ElimOver(int aliveAtStart, int alive) {
    return alive == 0 || (aliveAtStart >= 2 && alive <= 1);
}

// Personal bests listed best first; players with none go last. order gets
// the indexes of scores, sorted; ties keep their order.
static ID_INLINE void OLY_SortPBs(int *order, const int *scores, int n, qboolean higherIsBetter) {
    int i, j;

    for (i = 0; i < n; i++) {
        int k = i, s = scores[i];

        for (j = i; j > 0; j--) {
            int t = scores[order[j - 1]];
            qboolean ahead = s != OLY_NO_SCORE && (t == OLY_NO_SCORE || (higherIsBetter ? s > t : s < t));

            if (!ahead) {
                break;
            }
            order[j] = order[j - 1];
        }
        order[j] = k;
    }
}

// Appends text to out, after a line break when the line it is on would get
// wider than width visible characters. lineLen: visible length of the last line.
static ID_INLINE void OLY_AppendWrapped(char *out, int size, int *lineLen, const char *sep, const char *text, int width) {
    int len = Q_PrintStrlen(text), sepLen = Q_PrintStrlen(sep);

    if (*lineLen > 0 && *lineLen + sepLen + len > width) {
        Q_strcat(out, size, "\n");
        *lineLen = 0;
    } else if (*lineLen > 0) {
        Q_strcat(out, size, sep);
        *lineLen += sepLen;
    }
    Q_strcat(out, size, text);
    *lineLen += len;
}

// Text as lines of at most width visible characters, broken at spaces (a
// longer word keeps its own line). Lines are separated by '\n'.
static ID_INLINE void OLY_WrapText(const char *text, int width, char *out, int size) {
    char word[256];
    int lineLen = 0;

    out[0] = '\0';
    while (*text) {
        int n = 0;

        while (*text == ' ') {
            text++;
        }
        while (*text && *text != ' ' && n < (int)sizeof(word) - 1) {
            word[n++] = *text++;
        }
        word[n] = '\0';
        if (n) {
            OLY_AppendWrapped(out, size, &lineLen, " ", word, width);
        }
    }
}

// "prefix item, item, ..." as lines of at most width visible characters; a
// line only breaks between items. Lines are separated by '\n'.
static ID_INLINE void OLY_JoinList(const char *prefix, const char **items, int n, int width, char *out, int size) {
    int i, lineLen = 0;

    out[0] = '\0';
    OLY_AppendWrapped(out, size, &lineLen, "", prefix, width);
    for (i = 0; i < n; i++) {
        OLY_AppendWrapped(out, size, &lineLen, i ? ", " : " ", items[i], width);
    }
}

// One chat line of at most width visible characters (colour codes take no
// room): longer text is cut at the last space that leaves room for "...", or
// mid-word when there is no such space.
static ID_INLINE void OLY_CutLine(const char *text, int width, char *out, int size) {
    const char *p, *cut = NULL;
    int vis = 0, budget = width - 3;

    if (Q_PrintStrlen(text) <= width) {
        Q_strncpyz(out, text, size);
        return;
    }
    for (p = text; *p; p++) {
        if (Q_IsColorString(p)) {
            p++;
            continue;
        }
        if (*p == ' ' && vis <= budget) {
            cut = p;  // the text before this space fits
        }
        if (vis == budget && !cut) {
            cut = p;  // no space in reach: cut the word
        }
        if (vis >= budget) {
            break;
        }
        vis++;
    }
    if (!cut) {
        cut = p;
    }
    while (cut > text && cut[-1] == ' ') {
        cut--;
    }
    Q_strncpyz(out, text, (int)(cut - text) + 1 < size ? (int)(cut - text) + 1 : size);
    Q_strcat(out, size, "...");
}

// "prefix item, item, ..." on one line of at most width visible characters;
// items that do not fit become " +N more". Nothing when there are no items.
static ID_INLINE void OLY_JoinListLine(const char *prefix, const char **items, int n, int width, char *out, int size) {
    int i, lineLen;

    out[0] = '\0';
    if (n <= 0) {
        return;
    }
    Q_strcat(out, size, prefix);
    lineLen = Q_PrintStrlen(prefix);
    for (i = 0; i < n; i++) {
        const char *sep = i ? ", " : " ";
        int rest = n - i - 1;
        int more = rest ? (int)strlen(va(" +%d more", rest)) : 0;
        int len = (int)strlen(sep) + Q_PrintStrlen(items[i]);

        if (lineLen + len + more > width) {
            Q_strcat(out, size, va(" +%d more", n - i));
            return;
        }
        Q_strcat(out, size, sep);
        Q_strcat(out, size, items[i]);
        lineLen += len;
    }
}

// The intro in the chat: at most three lines of at most width visible
// characters each. "Title: brief", the format line and the PBs line; empty
// parts are left out. Returns the number of lines; each ends with '\n'.
static ID_INLINE int OLY_IntroChat(const char *title, const char *brief, const char *format, const char *pbs,
                                   int width, char *out, int size) {
    char line[MAX_STRING_CHARS];
    const char *parts[3];
    int i, lines = 0;

    parts[0] = va("^3%s:^7 %s", title, brief);
    parts[1] = format;
    parts[2] = pbs;
    out[0] = '\0';
    for (i = 0; i < 3; i++) {
        if (!parts[i] || !Q_PrintStrlen(parts[i])) {
            continue;
        }
        OLY_CutLine(parts[i], width, line, sizeof(line));
        Q_strcat(out, size, line);
        Q_strcat(out, size, "\n");
        lines++;
    }
    return lines;
}

// oly_cur, the CS_OLY_CUR configstring: the event the cgame shows marks for,
// "event\unit\decimals\higherIsBetter\phase\title" (the cgame reads it with
// CG_OlympicsParseCur, cg_olympics.h). Empty when no event is set. A
// backslash inside a field would shift the ones after it: it becomes '/'.
static ID_INLINE void OLY_FormatCur(char *out, int size, const char *event, const char *unit, int decimals,
                                    qboolean higherIsBetter, const char *phase, const char *title) {
    char *p;

    if (!event || !event[0]) {
        out[0] = '\0';
        return;
    }
    Com_sprintf(out, size, "%s\x01%s\x01%d\x01%d\x01%s\x01%s", event, unit ? unit : "", decimals,
                higherIsBetter ? 1 : 0, phase ? phase : "", title ? title : "");
    for (p = out; *p; p++) {
        if (*p == '\\') {
            *p = '/';
        } else if (*p == '\x01') {
            *p = '\\';
        }
    }
}

// Bot pilot (O-13), long jump: jump now, lineDist units before the foul line
// (negative while behind it), running at speed with frames of frameSec. Two
// frames of margin: the take-off point is where the last ground frame ended,
// and a frame can be longer than the one before.
static ID_INLINE qboolean OLY_BotJumpNow(float lineDist, float speed, float frameSec) {
    return lineDist < 0 && speed > 0 && lineDist + 2 * speed * frameSec >= 0;
}

// Round medals for a ranking, best first: only people get them, and only
// people count for the minimum (bots run the events but never take a medal
// from anyone). medal[i] gets an olyMedal_t for ranked[i], by value (this
// header is used without g_olympics.h): 0 none, 1 gold, 2 silver, 3 bronze.
// Returns whether medals were given at all.
static ID_INLINE qboolean OLY_AssignMedals(const qboolean *bot, int n, qboolean complete, int minPlayers, int *medal) {
    int i, people = 0, place = 0;

    for (i = 0; i < n; i++) {
        medal[i] = 0;
        people += !bot[i];
    }
    if (!complete || people < minPlayers) {
        return qfalse;
    }
    for (i = 0; i < n && place < 3; i++) {
        if (!bot[i]) {
            medal[i] = 1 + place++;
        }
    }
    return qtrue;
}

// The flags (station markers and the long jump landing flag) are flat quads
// in the model's XZ plane: at a run's own yaw they are edge-on to a player
// looking down the runway, so they turn 90 degrees to face it.
#define OLY_FLAG_TURN 90.0f

static ID_INLINE float OLY_FlagYaw(float runYaw) {
    return AngleNormalize360(runYaw + OLY_FLAG_TURN);
}

#endif
