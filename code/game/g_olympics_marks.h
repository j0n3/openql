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

#endif
