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
// "event\unit\decimals\higherIsBetter\phase\title\end\heat" (the cgame
// reads it with CG_OlympicsParseCur, cg_olympics.h). Empty when no event is
// set. A backslash inside a field would shift the ones after it: it becomes
// '/'. O-40, for the HUD's countdown: end is when the phase (or the heat)
// ends on the server's clock (level.time, the clock of the cgame's cg.time),
// 0 for no end, or minus the time left while the game is paused (the clock
// then stands still); heat is "heat/heats/running" during a heats
// competition ("2/3/1": heat 2 of 3 is on; "2/3/0": its countdown to GO),
// else empty. The phase's end is sent once per phase, not every frame.
static ID_INLINE void OLY_FormatCur(char *out, int size, const char *event, const char *unit, int decimals,
                                    qboolean higherIsBetter, const char *phase, const char *title, int end,
                                    const char *heat) {
    char *p;

    if (!event || !event[0]) {
        out[0] = '\0';
        return;
    }
    Com_sprintf(out, size, "%s\x01%s\x01%d\x01%d\x01%s\x01%s\x01%d\x01%s", event, unit ? unit : "", decimals,
                higherIsBetter ? 1 : 0, phase ? phase : "", title ? title : "", end, heat ? heat : "");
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

// Bot pilot (O-22): how far off a take-off is for a bot's skill (1 to 5).
// r is a random number in -1..1 (0..1 for an error one way only); maxErr is
// the error at skill 1 (0: none, oly_botError 0). A skill 5 bot is off by a
// fifth of that at most.
static ID_INLINE float OLY_BotSkillError(float skill, float maxErr, float r) {
    if (skill < 1) {
        skill = 1;
    } else if (skill > 5) {
        skill = 5;
    }
    return r * maxErr * (6 - skill) / 5;
}

// The largest take-off errors, at skill 1: the long jump's only ever makes
// the jump early (64 u, 2 m), so a bot never fouls; the hurdles' goes either
// way, but stays inside what clears the hurdle (tests: TestBotPilots).
#define OLY_BOT_JUMP_ERROR   64.0f
#define OLY_BOT_HURDLE_ERROR 24.0f
#define OLY_BOT_JUMP_VEL     275.0f  // pm_jumpVelocity: the hurdles' timing, before any chain jump

// Hurdles: jump now, hurdleDist units from the next hurdle's centre (0 or
// less: none ahead). The best take-off is the time to the top of the jump
// ahead of it, so the player's box is over the bar at the top of the jump;
// the frame nearest that point jumps. A bot that has run into a hurdle
// (slow, right against it) jumps at once.
static ID_INLINE qboolean OLY_BotHurdleJumpNow(float hurdleDist, float speed, float frameSec, float jumpVel,
                                               float gravity) {
    float best;

    if (hurdleDist <= 0 || gravity <= 0) {
        return qfalse;
    }
    best = speed > 0 ? speed * jumpVel / gravity + speed * frameSec / 2 : 0;
    return hurdleDist <= (best > 24 ? best : 24);
}

// O-44, slick: the ground accelerates as the air does (pm_airaccelerate 1,
// VQ3 and CPM alike), adding up to wishSpeed along the wish direction only
// while the velocity's part along it is below wishSpeed. The slide lap's bot
// wishes at this angle (degrees) off its velocity, to the side it wants to
// turn: below cap, the velocity's part along the wish stays a little under
// wishSpeed, so every frame adds a full step (a player's strafe on ice);
// from cap, at right angles (turning only), and past cap + 50 a little
// against it (shedding speed).
static ID_INLINE float OLY_SlickStrafeAngle(float speed, float wishSpeed, float cap) {
    float along = wishSpeed * 0.94f;

    if (speed > cap + 50.0f) {
        return 100.0f;
    }
    if (speed >= cap) {
        return 90.0f;
    }
    if (speed <= along) {
        return 0.0f;
    }
    return (float)(acos(along / speed) * 180.0 / M_PI);
}

// O-44, slick: the forward move that, wished straight against the velocity,
// takes this frame's speed off and no more (a full move would overshoot and
// leave the player sliding back the other way, never still).
static ID_INLINE int OLY_SlickBrakeMove(float speed, float frameSec, float wishSpeed) {
    float step = wishSpeed * frameSec;  // what a full move takes off in a frame (accelerate 1)
    int move;

    if (step <= 0 || speed <= 0) {
        return 0;
    }
    move = (int)(127.0f * speed / step);
    return move > 127 ? 127 : (move < 1 ? 1 : move);
}

// O-57, bobsleigh: the bot's aim on a station's path (the chute's line, in
// order): the point lookahead units on along the path from where o stands
// beside it (its nearest point, or the stretch just before it if o is not
// past that yet). Past the last point it goes on along the last stretch.
// Returns the nearest point's index, -1 with no path.
static ID_INLINE int OLY_PathAim(const float (*path)[3], int n, const float *o, float lookahead, float *aim) {
    int i, best = 0, j;
    float bestD = -1, t = 0, left = lookahead;

    if (n <= 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        float dx = path[i][0] - o[0], dy = path[i][1] - o[1], dz = path[i][2] - o[2];
        float d = dx * dx + dy * dy + dz * dz;

        if (bestD < 0 || d < bestD) {
            bestD = d;
            best = i;
        }
    }
    // the stretch o is on: before the nearest point if o has not passed it
    j = best;
    if (best > 0) {
        const float *a = path[best - 1], *b = path[best];
        float ux = b[0] - a[0], uy = b[1] - a[1], len2 = ux * ux + uy * uy;

        if (len2 > 0 && ((o[0] - b[0]) * ux + (o[1] - b[1]) * uy) < 0) {
            j = best - 1;
        }
    }
    for (; j < n - 1; j++) {
        const float *a = path[j], *b = path[j + 1];
        float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        float len = (float)sqrt(ux * ux + uy * uy);

        if (len <= 0) {
            continue;
        }
        t = ((o[0] - a[0]) * ux + (o[1] - a[1]) * uy) / len;  // o's place along this stretch (first one only)
        t = t < 0 ? 0 : t;
        if (t + left <= len) {
            float f = (t + left) / len;

            aim[0] = a[0] + ux * f, aim[1] = a[1] + uy * f, aim[2] = a[2] + uz * f;
            return best;
        }
        left -= len - t;
        o = b;  // the next stretches start at their first point
    }
    if (n == 1) {
        aim[0] = path[0][0], aim[1] = path[0][1], aim[2] = path[0][2];
    } else {
        const float *a = path[n - 2], *b = path[n - 1];
        float ux = b[0] - a[0], uy = b[1] - a[1], len = (float)sqrt(ux * ux + uy * uy);

        aim[0] = b[0] + (len > 0 ? ux / len * left : 0);
        aim[1] = b[1] + (len > 0 ? uy / len * left : 0);
        aim[2] = b[2];
    }
    return best;
}

// O-57, bobsleigh: back at a checkpoint after the lava, a rider is pushed
// off along it this fast (u/s). Still on a gentle slope of ice nobody would
// move: Quake zeroes a horizontal speed under 1 u/s on the ground, and below
// about 9 degrees gravity adds less than that in a frame.
#define OLY_BOB_RESTART 320.0f

// O-57, bobsleigh: how far along the path the bot looks, at this speed.
#define OLY_BOB_LOOK_MIN  320.0f
#define OLY_BOB_LOOK_TIME 0.3f
static ID_INLINE float OLY_BobLookahead(float speed) {
    return speed * OLY_BOB_LOOK_TIME > OLY_BOB_LOOK_MIN ? speed * OLY_BOB_LOOK_TIME : OLY_BOB_LOOK_MIN;
}

// O-57, bobsleigh: where o is beside the path: the stretch (path[j] to
// path[j + 1]) it is along, its direction (dir, unit, flat), o's distance to
// the left of it (side) and its velocity v across it (to the left). The
// stretch is the one just before the nearest point unless o is past that
// point. qfalse with fewer than two points.
static ID_INLINE qboolean OLY_PathBeside(const float (*path)[3], int n, const float *o, const float *v, float *dir,
                                         float *side, float *sideVel) {
    int i, best = 0, j;
    float bestD = -1, len;

    if (n < 2) {
        return qfalse;
    }
    for (i = 0; i < n; i++) {
        float dx = path[i][0] - o[0], dy = path[i][1] - o[1], dz = path[i][2] - o[2];
        float d = dx * dx + dy * dy + dz * dz;

        if (bestD < 0 || d < bestD) {
            bestD = d;
            best = i;
        }
    }
    j = best < n - 1 ? best : n - 2;
    if (best > 0 && ((o[0] - path[best][0]) * (path[best][0] - path[best - 1][0]) +
                     (o[1] - path[best][1]) * (path[best][1] - path[best - 1][1])) < 0) {
        j = best - 1;
    }
    dir[0] = path[j + 1][0] - path[j][0];
    dir[1] = path[j + 1][1] - path[j][1];
    len = (float)sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    if (len <= 0) {
        return qfalse;
    }
    dir[0] /= len, dir[1] /= len;
    *side = dir[0] * (o[1] - path[j][1]) - dir[1] * (o[0] - path[j][0]);
    *sideVel = dir[0] * v[1] - dir[1] * v[0];
    return qtrue;
}

// O-57, bobsleigh: the bot's wish (yaw, degrees, and whether to hold
// forward). On ice the only control is sideways: a wish at right angles to
// the velocity pushes across it at about wishSpeed per second each second
// (accelerate 1), and a wish along it does nothing past the wish speed. So
// the bot steers its drift across the path: it wants to come back to the
// line no faster than it can stop there (OLY_BOB_LAT_ACCEL), at most
// OLY_BOB_LAT_SPEED, and pushes left or right of its velocity to get that.
// On the line, below cap, it strafes for speed as the slide lap's bot does,
// on the side the line wants. Slower than OLY_BOB_PUSH it pushes straight
// at the aim (the start).
#define OLY_BOB_PUSH      280.0f
#define OLY_BOB_LAT_ACCEL 280.0f
#define OLY_BOB_LAT_SPEED 600.0f
#define OLY_BOB_LAT_BAND  40.0f
static ID_INLINE float OLY_BobWishYaw(float velYaw, float aimYaw, float speed, float side, float sideVel,
                                      float wishSpeed, float cap, int *forward) {
    float want, miss = side > 0 ? side - 8.0f : side + 8.0f;

    *forward = 127;
    if (speed < OLY_BOB_PUSH) {
        return aimYaw;
    }
    if (side * miss <= 0) {
        miss = 0;  // within 8 units: on the line
    }
    want = (float)sqrt(2.0f * OLY_BOB_LAT_ACCEL * (miss > 0 ? miss : -miss));
    want = want > OLY_BOB_LAT_SPEED ? OLY_BOB_LAT_SPEED : want;
    want = miss > 0 ? -want : want;  // left of the line: drift right, and the other way
    if (sideVel < want - OLY_BOB_LAT_BAND) {
        return velYaw + 90.0f;  // push left
    }
    if (sideVel > want + OLY_BOB_LAT_BAND) {
        return velYaw - 90.0f;  // push right
    }
    if (speed < cap) {
        return velYaw + (sideVel < want ? 1 : -1) * OLY_SlickStrafeAngle(speed, wishSpeed, cap);
    }
    *forward = 0;
    return aimYaw;
}

// Long jump without a station: jump now, runDist units into a run-up of at
// most runUp. The take-off frame's move counts as run-up too, so the jump
// comes a frame earlier than OLY_BotJumpNow's at a line.
static ID_INLINE qboolean OLY_BotRunUpJumpNow(float runDist, float runUp, float speed, float frameSec) {
    return OLY_BotJumpNow(runDist + speed * frameSec - runUp, speed, frameSec);
}

// A running jump's length on flat ground.
static ID_INLINE float OLY_BotFlight(float speed, float jumpVel, float gravity) {
    return gravity > 0 ? 2 * speed * jumpVel / gravity : 0;
}

// The run-up to take when clear units are free ahead (flat, no wall) and the
// jump needs flight of them: at most runUp, and none (0) when too short to
// get up to speed.
static ID_INLINE float OLY_BotRunUpFor(float clear, float runUp, float flight) {
    float run = clear - flight;

    if (run > runUp) {
        run = runUp;
    }
    return run < 64 ? 0 : run;
}

// O-23: the long jump with a station, athletics style. One frame of the
// run-up, in the take-off line's frame: d0 and d1 are how far past the line
// the player was at the frame's start and end (negative before it); wide:
// the move went over the line wide of the runway (or far above or below it).
// The run-up is free: hops and landings before the line change nothing. The
// measured jump is the one in the air as it goes over the line on the runway.
typedef enum {
    OLY_RUNUP_ON,       // still running up
    OLY_RUNUP_JUMP,     // over the line in the air, on the runway: the measured jump
    OLY_RUNUP_STEPPED,  // on the ground on or past the line: stepped on it
    OLY_RUNUP_WIDE      // past the line in the air, but not over it on the runway
} olyRunUp_t;

static ID_INLINE olyRunUp_t OLY_LongJumpRunUp(float d0, float d1, qboolean onGround, qboolean wide) {
    if (d1 < 0) {
        return OLY_RUNUP_ON;
    }
    if (onGround) {
        return OLY_RUNUP_STEPPED;
    }
    return (d0 < 0 && !wide) ? OLY_RUNUP_JUMP : OLY_RUNUP_WIDE;
}

// O-23: the long jump bot hops down the runway while a hop of flight units
// still lands OLY_BOT_HOP_GAP before the line; then it runs the rest on the
// ground (long enough that the jump is no chain jump) and jumps at the line
// (OLY_BotJumpNow). lineDist is negative before the line.
#define OLY_BOT_HOP_GAP   192.0f
#define OLY_BOT_HOP_SPEED 250.0f  // up to running speed first

static ID_INLINE qboolean OLY_BotHopNow(float lineDist, float speed, float flight) {
    return speed >= OLY_BOT_HOP_SPEED && lineDist + flight + OLY_BOT_HOP_GAP < 0;
}

// O-24: start areas. startDist is how far a player is past a station's start
// (negative behind it) and side how far off its centre line; the start area
// reaches back units behind the start. Behind it, a run-up would be longer
// than the station's.
static ID_INLINE qboolean OLY_BehindStartArea(float startDist, float back) {
    return startDist < -back;
}

// Courses (time trial, hurdles, sprint): the start box, where a run is armed
// standing still, is behind the start line, at most back units, and within
// width of the centre line. The clock starts on the way out over the line.
static ID_INLINE qboolean OLY_InStartBox(float startDist, float side, float back, float width) {
    return startDist < 0 && !OLY_BehindStartArea(startDist, back) && side >= -width && side <= width;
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

/*
==============================================================================
O-28: the generic parts the new events share (g_oly_generic.c): gates,
targets, penalties, accuracy, and the check of every event's texts. Pure
functions, so the records regression test covers them.
==============================================================================
*/

// A gate across a course: its centre is a standing position (floor + 24),
// yaw the direction it is passed in, width half its width, height how far
// it reaches above and below the centre. Stations list them in order.
typedef struct {
    float origin[3];
    float yaw;
    float width;
    float height;
} olyGate_t;

#define OLY_GATE_HEIGHT 128.0f  // a gate's height when the station gives none
#define OLY_GATE_NEAR   4.0f    // a gate's plane crossed within this many widths of it is a missed gate

typedef enum {
    OLY_GATE_NONE,    // the move did not go through the gate's plane forward, near it
    OLY_GATE_PASSED,  // through the gate
    OLY_GATE_WIDE     // through its plane, beside it (or over or under it): missed
} olyGateCross_t;

// The move from a to b against one gate.
static ID_INLINE olyGateCross_t OLY_GateCross(const olyGate_t *g, const float *a, const float *b) {
    float dx = (float)cos(DEG2RAD(g->yaw)), dy = (float)sin(DEG2RAD(g->yaw));
    float d0 = (a[0] - g->origin[0]) * dx + (a[1] - g->origin[1]) * dy;
    float d1 = (b[0] - g->origin[0]) * dx + (b[1] - g->origin[1]) * dy;
    float frac, px, py, pz, side, height = g->height > 0 ? g->height : OLY_GATE_HEIGHT;

    if (!(d0 < 0 && d1 >= 0)) {
        return OLY_GATE_NONE;
    }
    frac = d0 / (d0 - d1);
    px = a[0] + (b[0] - a[0]) * frac;
    py = a[1] + (b[1] - a[1]) * frac;
    pz = a[2] + (b[2] - a[2]) * frac;
    side = (py - g->origin[1]) * dx - (px - g->origin[0]) * dy;
    if (side < 0) {
        side = -side;
    }
    if (side <= g->width && pz >= g->origin[2] - height && pz <= g->origin[2] + height) {
        return OLY_GATE_PASSED;
    }
    return side <= g->width * OLY_GATE_NEAR ? OLY_GATE_WIDE : OLY_GATE_NONE;
}

// A course's gates, in order, for one move from a to b. *next is the next
// gate to pass. Passing a later gate first misses the ones before it; going
// through the plane of the next one beside it misses that one. Returns how
// many gates were missed in this move (0 or more); *next moves on past
// every gate passed or missed.
static ID_INLINE int OLY_GateStep(const olyGate_t *gates, int numGates, int *next, const float *a, const float *b) {
    int k;

    for (k = *next; k < numGates; k++) {
        olyGateCross_t c = OLY_GateCross(&gates[k], a, b);

        if (c == OLY_GATE_PASSED) {
            int missed = k - *next;

            *next = k + 1;
            return missed;
        }
        if (c == OLY_GATE_WIDE && k == *next) {
            *next = k + 1;
            return 1;
        }
    }
    return 0;
}

// A timed mark with its penalty (both in ms), never past the largest mark.
static ID_INLINE int OLY_PenaltyTime(int msec, int penalty) {
    if (penalty <= 0) {
        return msec;
    }
    return msec > 0x7ffffffe - penalty ? 0x7ffffffe : msec + penalty;
}

// Accuracy as a mark: thousandths of a percent (decimals 1 shows "87.5 %").
static ID_INLINE int OLY_Accuracy(int hits, int shots) {
    if (shots <= 0 || hits <= 0) {
        return 0;
    }
    if (hits > shots) {
        hits = shots;
    }
    return (int)((long long)hits * 100000 / shots);
}

// Targets: a sphere (size is its radius) or an axis aligned box (size is
// half its side), at origin. They pop up after delay ms, stay up ms (0:
// until hit), and move: along a path (origin, path[0], ... and back to
// origin, looping, at speed u/s), or thrown from origin with launch velocity
// under gravity (a skeet launcher), or stand still.
#define OLY_TARGET_MAX_PATH 8
#define OLY_TARGET_MODEL "models/powerups/health/mega_sphere.md3"

typedef enum {
    OLY_SHAPE_SPHERE,
    OLY_SHAPE_BOX
} olyShape_t;

typedef struct {
    float origin[3];
    int shape;            // olyShape_t
    float size;
    int delay;            // ms from the call that spawns it to when it pops up
    int up;               // ms it stays up (0: until hit)
    int numPath;
    float path[OLY_TARGET_MAX_PATH][3];
    float speed;          // along the path, u/s
    qboolean launched;    // thrown with launch[] from origin
    float launch[3];
    char model[64];       // empty: OLY_TARGET_MODEL
} olyTargetDef_t;

// Where a target on a looping path is t ms after it started there.
static ID_INLINE void OLY_PathPos(const float *origin, const float (*path)[3], int numPath, float speed, int t,
                                  float *out) {
    float len = 0, d;
    int k, n = numPath + 1;

    out[0] = origin[0], out[1] = origin[1], out[2] = origin[2];
    if (numPath <= 0 || speed <= 0 || t <= 0) {
        return;
    }
    for (k = 0; k < n; k++) {
        const float *p = k ? path[k - 1] : origin, *q = k < numPath ? path[k] : origin;

        len += (float)sqrt((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]));
    }
    if (len <= 0) {
        return;
    }
    d = (float)fmod(speed * t / 1000.0, len);
    for (k = 0; k < n; k++) {
        const float *p = k ? path[k - 1] : origin, *q = k < numPath ? path[k] : origin;
        float seg = (float)sqrt((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) +
                                (q[2] - p[2]) * (q[2] - p[2]));

        if (d <= seg || k == n - 1) {
            float f = seg > 0 ? d / seg : 0;

            out[0] = p[0] + (q[0] - p[0]) * f;
            out[1] = p[1] + (q[1] - p[1]) * f;
            out[2] = p[2] + (q[2] - p[2]) * f;
            return;
        }
        d -= seg;
    }
}

// Where a launched target is t ms after the throw.
static ID_INLINE void OLY_LaunchPos(const float *origin, const float *vel, float gravity, int t, float *out) {
    float s = t > 0 ? t / 1000.0f : 0;

    out[0] = origin[0] + vel[0] * s;
    out[1] = origin[1] + vel[1] * s;
    out[2] = origin[2] + vel[2] * s - 0.5f * gravity * s * s;
}

// O-49: the moving targets take a new shape each round. The station file
// gives one path (or one set of throws); a round's seed (oly.targetSeed)
// reshapes it in the round's copy of the station, so every player of that
// round shoots at the same thing and the next round at something else, of
// the same difficulty. Seed 0 leaves the station's own shape.
//
// A small seeded generator (splitmix32): the same seed, the same draws, on
// every platform.
static ID_INLINE unsigned OLY_RandNext(unsigned *state) {
    unsigned z;

    *state += 0x9e3779b9u;
    z = *state;
    z = (z ^ (z >> 16)) * 0x85ebca6bu;
    z = (z ^ (z >> 13)) * 0xc2b2ae35u;
    return z ^ (z >> 16);
}

// A draw in [0, 1).
static ID_INLINE float OLY_RandFloat(unsigned *state) {
    return (float)(OLY_RandNext(state) >> 8) / 16777216.0f;
}

// A seed of its own for one use of the round's seed (a target, a draw).
static ID_INLINE unsigned OLY_SeedFor(unsigned seed, unsigned what) {
    unsigned s = seed ^ (what * 0x632be5abu);

    return OLY_RandNext(&s);
}

// A looping path's difficulty: its length (origin, path..., back to origin),
// the turning at its corners, in degrees all round, and its shortest leg.
// At the same speed the same length is the same lap time, and the turning is
// how often a tracker has to change direction.
#define OLY_PATH_VARY_LEN    0.03f  // a new path: its length within 3 % of the station's
#define OLY_PATH_VARY_TURN   0.20f  // ... its turning within 20 %
#define OLY_PATH_VARY_LEG    0.40f  // ... no leg shorter than 40 % of the station's mean leg
#define OLY_PATH_VARY_JITTER 0.25f  // ... each corner moved up to this share of the path's box, each way
#define OLY_PATH_VARY_TRIES  2000

static ID_INLINE void OLY_PathMetrics(const float *origin, const float (*path)[3], int numPath, float *len,
                                      float *turn, float *minLeg) {
    int k, n = numPath + 1;

    *len = *turn = 0;
    *minLeg = 0;
    for (k = 0; k < n && numPath > 0; k++) {
        const float *a = k ? path[k - 1] : origin, *b = k < numPath ? path[k] : origin;
        const float *c = k + 1 < numPath ? path[k + 1] : (k + 1 == numPath ? origin : path[0]);
        float u[3], v[3], nu, nv;
        int i;

        for (i = 0; i < 3; i++) {
            u[i] = b[i] - a[i];
            v[i] = c[i] - b[i];
        }
        nu = (float)sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        nv = (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        *len += nu;
        if (k == 0 || nu < *minLeg) {
            *minLeg = nu;
        }
        if (nu > 0 && nv > 0) {
            double d = (u[0] * v[0] + u[1] * v[1] + u[2] * v[2]) / (nu * nv);

            *turn += (float)(acos(d < -1 ? -1 : d > 1 ? 1 : d) * 180.0 / M_PI);
        }
    }
}

// Whether a reshaped path keeps the station's difficulty (len0, turn0: the station's).
static ID_INLINE qboolean OLY_PathFair(float len0, float turn0, int corners, float len, float turn, float minLeg) {
    return fabs(len - len0) <= OLY_PATH_VARY_LEN * len0 && fabs(turn - turn0) <= OLY_PATH_VARY_TURN * turn0 &&
           minLeg >= OLY_PATH_VARY_LEG * len0 / corners;
}

// The horizontal axis a station's mirror flips: the one across its yaw
// (yaw 90 looks down +y, so x flips).
static ID_INLINE int OLY_MirrorAxis(float yaw) {
    double a = yaw * M_PI / 180.0;

    return fabs(cos(a)) > fabs(sin(a)) ? 1 : 0;
}

// A path target reshaped by seed: its corners (origin and path) in a new
// order, maybe mirrored across the station's yaw, each moved a little, all
// inside the box the station's corners span (so inside the venue, as the
// station's path is), until one keeps the difficulty (OLY_PathFair). The
// speed stays. When no draw passes (it should not happen), the station's
// path turned round or mirrored, which keeps it exactly. Other targets are
// copied.
static ID_INLINE void OLY_PathVary(const olyTargetDef_t *base, olyTargetDef_t *out, float yaw, unsigned seed) {
    float corners[OLY_TARGET_MAX_PATH + 1][3], lo[3], hi[3], len0, turn0, leg0, len, turn, leg;
    int n = base->numPath + 1, i, k, tries, axis = OLY_MirrorAxis(yaw);
    unsigned rnd = seed;

    *out = *base;
    if (!seed || base->launched || base->numPath < 2 || base->speed <= 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        const float *p = i ? base->path[i - 1] : base->origin;

        for (k = 0; k < 3; k++) {
            corners[i][k] = p[k];
            lo[k] = i ? (p[k] < lo[k] ? p[k] : lo[k]) : p[k];
            hi[k] = i ? (p[k] > hi[k] ? p[k] : hi[k]) : p[k];
        }
    }
    OLY_PathMetrics(base->origin, (const float (*)[3])base->path, base->numPath, &len0, &turn0, &leg0);
    for (tries = 0; tries < OLY_PATH_VARY_TRIES; tries++) {
        int order[OLY_TARGET_MAX_PATH + 1];
        qboolean mirror = OLY_RandFloat(&rnd) < 0.5f;

        for (i = 0; i < n; i++) {
            order[i] = i;
        }
        for (i = n - 1; i > 0; i--) {
            int j = (int)(OLY_RandFloat(&rnd) * (i + 1)), t = order[i];

            order[i] = order[j];
            order[j] = t;
        }
        for (i = 0; i < n; i++) {
            float *q = i ? out->path[i - 1] : out->origin;

            for (k = 0; k < 3; k++) {
                float v = corners[order[i]][k];

                if (mirror && k == axis) {
                    v = lo[k] + hi[k] - v;
                }
                v += (OLY_RandFloat(&rnd) * 2 - 1) * OLY_PATH_VARY_JITTER * (hi[k] - lo[k]);
                q[k] = v < lo[k] ? lo[k] : v > hi[k] ? hi[k] : v;
            }
        }
        OLY_PathMetrics(out->origin, (const float (*)[3])out->path, out->numPath, &len, &turn, &leg);
        if (OLY_PathFair(len0, turn0, n, len, turn, leg)) {
            return;
        }
    }
    // the station's own corners, turned round and/or mirrored
    {
        qboolean mirror = seed & 1, back = (seed >> 1) & 1;

        for (i = 0; i < n; i++) {
            int from = back ? (n - i) % n : i;
            float *q = i ? out->path[i - 1] : out->origin;

            for (k = 0; k < 3; k++) {
                q[k] = mirror && k == axis ? lo[k] + hi[k] - corners[from][k] : corners[from][k];
            }
        }
    }
}

#define OLY_VARY_MAX_LAUNCH 32  // throws dealt anew at most (a station has 24 targets at most)

// The station's throws (launched targets) dealt anew by seed: each keeps its
// own time (delay), but which throw comes then is shuffled, and when the
// station has a mirror image of a throw's launcher (the other house, across
// the start's yaw) the throws are dealt to the sides afresh, as many to each
// side as before. The same throws in another order: the same difficulty.
static ID_INLINE void OLY_LaunchesVary(const olyTargetDef_t *base, olyTargetDef_t *out, int num, const float *start,
                                       float yaw, unsigned seed) {
    int slots[OLY_VARY_MAX_LAUNCH], n = 0, i, k, axis = OLY_MirrorAxis(yaw);
    int order[OLY_VARY_MAX_LAUNCH], side[OLY_VARY_MAX_LAUNCH];
    unsigned rnd = seed;

    if (!seed) {
        return;
    }
    for (i = 0; i < num && n < OLY_VARY_MAX_LAUNCH; i++) {
        if (base[i].launched) {
            slots[n++] = i;
        }
    }
    for (i = 0; i < n; i++) {
        order[i] = slots[i];
        side[i] = base[slots[i]].origin[axis] > start[axis];
    }
    for (i = n - 1; i > 0; i--) {
        int j = (int)(OLY_RandFloat(&rnd) * (i + 1)), t = order[i];

        order[i] = order[j], order[j] = t;
        j = (int)(OLY_RandFloat(&rnd) * (i + 1)), t = side[i];
        side[i] = side[j], side[j] = t;
    }
    for (i = 0; i < n; i++) {
        const olyTargetDef_t *from = &base[order[i]];
        olyTargetDef_t *to = &out[slots[i]];
        int delay = base[slots[i]].delay;

        *to = *from;
        to->delay = delay;
        if ((from->origin[axis] > start[axis]) != side[i]) {
            // mirrored, if the station has a launcher there
            float m = 2 * start[axis] - from->origin[axis];

            for (k = 0; k < num; k++) {
                if (base[k].launched && fabs(base[k].origin[axis] - m) < 1 &&
                    fabs(base[k].origin[!axis] - from->origin[!axis]) < 1 &&
                    fabs(base[k].origin[2] - from->origin[2]) < 1) {
                    to->origin[axis] = m;
                    to->launch[axis] = -from->launch[axis];
                    break;
                }
            }
        }
    }
}

// Every target of a station reshaped for a round (seed 0: as the station has them).
static ID_INLINE void OLY_TargetsVary(const olyTargetDef_t *base, olyTargetDef_t *out, int num, const float *start,
                                      float yaw, unsigned seed) {
    int i;

    for (i = 0; i < num; i++) {
        OLY_PathVary(&base[i], &out[i], yaw, seed ? OLY_SeedFor(seed, (unsigned)i + 1) : 0);
    }
    OLY_LaunchesVary(base, out, num, start, yaw, seed ? OLY_SeedFor(seed, 0x5eedu) : 0);
}

// A shot from start along dir (unit length) up to range against a target at
// centre: whether it hits, and *dist, how far along the shot. widen makes the
// target that much bigger (a shotgun's spread at that distance is added by
// the caller with a second test).
static ID_INLINE qboolean OLY_ShotHits(const float *start, const float *dir, float range, const float *centre,
                                       int shape, float size, float *dist) {
    if (shape == OLY_SHAPE_BOX) {
        float tmin = 0, tmax = range;
        int i;

        for (i = 0; i < 3; i++) {
            float lo = centre[i] - size - start[i], hi = centre[i] + size - start[i];

            if (dir[i] > -1e-6f && dir[i] < 1e-6f) {
                if (lo > 0 || hi < 0) {
                    return qfalse;
                }
            } else {
                float t0 = lo / dir[i], t1 = hi / dir[i];

                if (t0 > t1) {
                    float x = t0;

                    t0 = t1;
                    t1 = x;
                }
                if (t0 > tmin) {
                    tmin = t0;
                }
                if (t1 < tmax) {
                    tmax = t1;
                }
                if (tmin > tmax) {
                    return qfalse;
                }
            }
        }
        *dist = tmin;
        return qtrue;
    } else {
        float oc[3], b, c, h;

        oc[0] = start[0] - centre[0], oc[1] = start[1] - centre[1], oc[2] = start[2] - centre[2];
        b = oc[0] * dir[0] + oc[1] * dir[1] + oc[2] * dir[2];
        c = oc[0] * oc[0] + oc[1] * oc[1] + oc[2] * oc[2] - size * size;
        if (c <= 0) {
            *dist = 0;  // the shot starts inside the target
            return qtrue;
        }
        h = b * b - c;
        if (b > 0 || h < 0) {
            return qfalse;  // behind the shooter, or wide of it
        }
        *dist = -b - (float)sqrt(h);
        return *dist <= range;
    }
}

// How far an explosion at p is from a target's surface (0: inside it).
static ID_INLINE float OLY_SplashDist(const float *p, const float *centre, int shape, float size) {
    float d[3], len;
    int i;

    for (i = 0; i < 3; i++) {
        d[i] = p[i] - centre[i];
    }
    if (shape == OLY_SHAPE_BOX) {
        for (i = 0; i < 3; i++) {
            float a = d[i] < 0 ? -d[i] : d[i];

            d[i] = a > size ? a - size : 0;
        }
        return (float)sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }
    len = (float)sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - size;
    return len > 0 ? len : 0;
}

// O-28, every event explains itself: why an event's texts are not good
// enough, or NULL. The brief goes on one chat line after the title
// ("Title: brief", width visible characters); the rules wrap into at most
// OLY_RULES_LINES chat lines; the howto, when there is one, fits one line.
#define OLY_RULES_LINES 4

static ID_INLINE const char *OLY_TextProblem(const char *title, const char *brief, const char *rules,
                                             const char *howto, int width) {
    char wrapped[2048];
    const char *p;
    int lines = 1;

    if (!title || !title[0]) {
        return "no title";
    }
    if (!brief || !brief[0]) {
        return "no brief";
    }
    if (Q_PrintStrlen(title) + 2 + Q_PrintStrlen(brief) > width) {
        return "brief too long for one chat line";
    }
    if (!rules || !rules[0]) {
        return "no rules";
    }
    if ((int)strlen(rules) >= (int)sizeof(wrapped) / 2) {
        return "rules too long";
    }
    OLY_WrapText(rules, width, wrapped, sizeof(wrapped));
    for (p = wrapped; *p; p++) {
        lines += *p == '\n';
    }
    if (lines > OLY_RULES_LINES) {
        return "rules longer than the chat lines they get";
    }
    if (howto && Q_PrintStrlen(howto) > width) {
        return "howto too long for one chat line";
    }
    return NULL;
}

// O-29, course events (run, bhopcurve, slalom, obstacles, iceline,
// icecircuit): their pure rules. Tests in tests/olympics_records_regression.c.

// run: feet on the ground. In the air and going up is a jump; walking off
// an edge only goes down, and a step up keeps the player on the ground.
#define OLY_RUN_JUMP_VZ 50.0f

static ID_INLINE qboolean OLY_RunJumped(qboolean onGround, float velZ) {
    return !onGround && velZ > OLY_RUN_JUMP_VZ;
}

// obstacles: standing this far below the last checkpoint is a fall (the
// course is 120 u above the pit; the steps up to it are 40 u each).
#define OLY_FALL_DROP 48.0f

static ID_INLINE qboolean OLY_FellOff(qboolean onGround, float z, float checkpointZ) {
    return onGround && z < checkpointZ - OLY_FALL_DROP;
}

// obstacles: the checkpoint a fall goes back to, the last gate passed (-1:
// none yet, the start).
static ID_INLINE int OLY_LastCheckpoint(int nextGate) {
    return nextGate > 0 ? nextGate - 1 : -1;
}

// slalom: touching a pole costs this much, once per touch (a touch counts
// when it begins, however long the player rubs along the pole).
#define OLY_SLALOM_PENALTY 2000

static ID_INLINE qboolean OLY_TouchBegins(qboolean touching, qboolean wasTouching) {
    return touching && !wasTouching;
}

// O-32, the aim events (g_oly_ev_aim.c): their pure rules.
#define OLY_AIM_FLICK_MISS     500    // flick rail: ms added per shot that hits nothing
#define OLY_AIM_FLICK_LETGO    1000   // ... per target let go (it hid again unhit)
#define OLY_AIM_RUNRAIL_LEFT   3000   // run and rail: ms added per target still up at the finish (O-42:
                                      // the same for the glass ones: more than a reload, so turning pays)
#define OLY_AIM_ROCKET_RADIUS  120.0f // moving target: a rocket scores within this of the ball
#define OLY_AIM_ROCKET_POINTS  10000  // ... and this much (thousandths: 10 points) on it

static ID_INLINE int OLY_AimFlickPenalty(int misses, int letGo) {
    return (misses > 0 ? misses * OLY_AIM_FLICK_MISS : 0) + (letGo > 0 ? letGo * OLY_AIM_FLICK_LETGO : 0);
}

static ID_INLINE int OLY_AimRunRailPenalty(int left) {
    return left > 0 ? left * OLY_AIM_RUNRAIL_LEFT : 0;
}

// Moving target: a rocket's points (thousandths) from how far from the
// ball's surface it went off: all of them on it, none at the radius.
static ID_INLINE int OLY_AimRocketPoints(float dist) {
    if (dist <= 0) {
        return OLY_AIM_ROCKET_POINTS;
    }
    if (dist >= OLY_AIM_ROCKET_RADIUS) {
        return 0;
    }
    return (int)(OLY_AIM_ROCKET_POINTS * (1.0f - dist / OLY_AIM_ROCKET_RADIUS) + 0.5f);
}

// Lightning tracking: the share of the time on target, as a mark
// (thousandths of a percent): cells that hit out of the cells the gun fires
// in that time (one every refire ms), so not firing counts as off target.
static ID_INLINE int OLY_AimTrackShare(int hits, int durationMs, int refireMs) {
    if (durationMs <= 0 || refireMs <= 0) {
        return 0;
    }
    return OLY_Accuracy(hits, durationMs / refireMs);
}

// The yaw (degrees, 0 to 360) from a to b.
static ID_INLINE float OLY_AimYawTo(const float *a, const float *b) {
    float yaw = (float)(atan2(b[1] - a[1], b[0] - a[0]) * 180.0 / M_PI);

    return yaw < 0 ? yaw + 360.0f : yaw;
}

// Down a range: how far p is from start along yaw (degrees), on the ground.
static ID_INLINE float OLY_AimRangeDist(const float *start, float yaw, const float *p) {
    double r = yaw * M_PI / 180.0;

    return (float)((p[0] - start[0]) * cos(r) + (p[1] - start[1]) * sin(r));
}

// Flick rail: the next target to show, drawn with r (0 to 1) from the ones
// not used yet (bits of used) at least apart degrees of yaw from the last
// one (prev, -1: none); when none is that far, from any not used. -1: all
// used.
static ID_INLINE int OLY_AimFlickNext(const float *yaws, int n, int used, int prev, float apart, float r) {
    int pass, k, count, pick;

    if (r < 0) {
        r = 0;
    }
    for (pass = 0; pass < 2; pass++) {
        count = 0;
        for (k = 0; k < n && k < 31; k++) {
            float d = prev >= 0 ? (float)fabs(fmod(yaws[k] - yaws[prev] + 540.0, 360.0) - 180.0) : 360.0f;

            count += !(used & (1 << k)) && (pass || d >= apart);
        }
        if (!count) {
            continue;
        }
        pick = (int)(r * count);
        if (pick >= count) {
            pick = count - 1;
        }
        for (k = 0; k < n && k < 31; k++) {
            float d = prev >= 0 ? (float)fabs(fmod(yaws[k] - yaws[prev] + 540.0, 360.0) - 180.0) : 360.0f;

            if (!(used & (1 << k)) && (pass || d >= apart) && pick-- == 0) {
                return k;
            }
        }
    }
    return -1;
}

// O-30, the movement jump events (g_oly_ev_jump.c): their pure rules. The
// numbers are in docs/olympics/BACKLOG.md (O-30).
#define OLY_CJ_RUNUP      256.0f  // circle jump: units moved from arming to the take-off, at most
#define OLY_RAMP_MIN_RISE 16.0f   // ramp jump: a take-off this far above the runway is on the ramp
#define OLY_TRAMP_RING    32.0f   // trampolines: the target's rings, one every metre
#define OLY_TRAMP_RINGS   10      // ... 10 points in the middle one, 1 in the tenth
#define OLY_ON_SQUARE     16.0f   // a player's box reaches this far past its origin: standing on an edge

// Circle jump, one frame from arming to the take-off: runDist is how far the
// player has moved since arming (every unit, so circling builds nothing),
// d1 how far past the take-off line (negative before it), velZ the upward
// speed. The jump is the first time the player leaves the ground, with a
// jump, behind the line.
typedef enum {
    OLY_CJ_ON,       // still on the ground behind the line, within the run-up
    OLY_CJ_JUMP,     // left the ground with a jump: the measured jump
    OLY_CJ_STEPPED,  // on the ground on or past the line
    OLY_CJ_LONG,     // moved more than OLY_CJ_RUNUP: that is a run-up
    OLY_CJ_NOJUMP    // in the air without jumping (fell, or was pushed)
} olyCircle_t;

static ID_INLINE olyCircle_t OLY_CircleJumpStep(float runDist, float d1, qboolean onGround, qboolean wasOnGround,
                                                float velZ) {
    if (onGround) {
        if (d1 >= 0) {
            return OLY_CJ_STEPPED;
        }
        return runDist > OLY_CJ_RUNUP ? OLY_CJ_LONG : OLY_CJ_ON;
    }
    if (!wasOnGround || velZ <= 0) {
        return OLY_CJ_NOJUMP;
    }
    return runDist > OLY_CJ_RUNUP ? OLY_CJ_LONG : OLY_CJ_JUMP;
}

// Ramp jump, one frame of the run-up: d1 is how far past the ramp's top edge
// the player is (negative before it); rise how high above the runway the
// player stands (on the ground) or last stood (in the air); wide: off to the
// side of the ramp. Hops on the runway and the ramp are part of the run-up;
// the measured flight is the one that goes past the edge after leaving the
// ramp.
typedef enum {
    OLY_RAMP_ON,       // still running up (or standing on the edge's lip)
    OLY_RAMP_JUMP,     // in the air past the edge, from the ramp: the measured flight
    OLY_RAMP_NOTRAMP,  // in the air past the edge, but the take-off was not on the ramp
    OLY_RAMP_WIDE,     // past the edge beside the ramp
    OLY_RAMP_AROUND    // on the ground past the edge, at the runway's height: went round it
} olyRamp_t;

static ID_INLINE olyRamp_t OLY_RampStep(float d1, qboolean onGround, float rise, qboolean wide) {
    if (d1 < 0) {
        return OLY_RAMP_ON;
    }
    if (wide) {
        return OLY_RAMP_WIDE;
    }
    if (onGround) {
        return rise >= OLY_RAMP_MIN_RISE ? OLY_RAMP_ON : OLY_RAMP_AROUND;
    }
    return rise >= OLY_RAMP_MIN_RISE ? OLY_RAMP_JUMP : OLY_RAMP_NOTRAMP;
}

// Whether p stands on the square around a gate's point (the gate's width is
// half its side), its box reaching margin units past the origin.
static ID_INLINE qboolean OLY_OnSquare(const olyGate_t *g, const float *p, float margin) {
    return (float)fabs(p[0] - g->origin[0]) <= g->width + margin &&
           (float)fabs(p[1] - g->origin[1]) <= g->width + margin;
}

// Trampolines: which of the n pads (the station's gates, in order) p is
// over, -1 none.
static ID_INLINE int OLY_PadUnder(const olyGate_t *pads, int n, const float *p, float margin) {
    int k;

    for (k = 0; k < n; k++) {
        if (OLY_OnSquare(&pads[k], p, margin)) {
            return k;
        }
    }
    return -1;
}

// Trampolines: a pad touched while next is the one due. 1: it is that one;
// 0: no pad of the row, or one already used; -1: a pad skipped.
static ID_INLINE int OLY_PadStep(int pad, int next) {
    if (pad < 0 || pad < next) {
        return 0;
    }
    return pad == next ? 1 : -1;
}

// Trampolines: the landing's points (thousandths) from its distance to the
// target's centre: 10 in the middle ring, one less each metre out, none past
// the tenth.
static ID_INLINE int OLY_TrampolinePoints(float dist) {
    int ring;

    if (dist < 0) {
        dist = 0;
    }
    ring = (int)(dist / OLY_TRAMP_RING);
    return ring >= OLY_TRAMP_RINGS ? 0 : (OLY_TRAMP_RINGS - ring) * 1000;
}

// Controlled fall: a landing at p, standing on level (0: the top, at topZ;
// k: on domes[k - 1]) of n domes going down. On the same dome (a hop, or a
// step down its cap) nothing changes; the next one down is a level more;
// anywhere else ends the try. O-59: the platforms are domes, each gate the
// standing point on its top and its radius as the width. Only a dome's cap
// can be stood on (its sides are too steep), so a landing on it is within
// the radius (and the box's reach past it) and between the top and a radius
// below it.
typedef enum {
    OLY_DROP_SAME,    // back on the dome the player was on
    OLY_DROP_NEXT,    // on the next dome down
    OLY_DROP_MISSED   // anywhere else: the ground, or a dome skipped
} olyDrop_t;

static ID_INLINE qboolean OLY_OnDome(const olyGate_t *d, const float *p) {
    float dx = p[0] - d->origin[0], dy = p[1] - d->origin[1], r = d->width + OLY_ON_SQUARE;

    return dx * dx + dy * dy <= r * r && p[2] <= d->origin[2] + 2 && p[2] >= d->origin[2] - d->width;
}

static ID_INLINE olyDrop_t OLY_DropLanding(const olyGate_t *domes, int n, int level, const float *p, float topZ) {
    if (level <= 0 || level > n ? (float)fabs(p[2] - topZ) <= 2 : OLY_OnDome(&domes[level - 1], p)) {
        return OLY_DROP_SAME;
    }
    if (level >= 0 && level < n && OLY_OnDome(&domes[level], p)) {
        return OLY_DROP_NEXT;
    }
    return OLY_DROP_MISSED;
}

// Bot pilots (trampolines, drop): where a body at p moving at v comes down
// to height z under gravity, on the way down (out: x, y). qfalse when it
// never gets that low.
static ID_INLINE qboolean OLY_LandingPoint(const float *p, const float *v, float z, float gravity, float *out) {
    float dz = p[2] - z, d, t;

    if (gravity <= 0) {
        return qfalse;
    }
    d = v[2] * v[2] + 2 * gravity * dz;
    if (d < 0) {
        return qfalse;
    }
    t = (v[2] + (float)sqrt(d)) / gravity;
    if (t < 0) {
        return qfalse;
    }
    out[0] = p[0] + v[0] * t;
    out[1] = p[1] + v[1] * t;
    return qtrue;
}

/*
==============================================================================
O-31, weapon movement events (g_oly_ev_weapon.c): rjlong, rjdouble, pcheight,
pctime, pcledges, gjlong, gjplatform, rpcombo, rjtunnel
==============================================================================
*/

// Rocket long jump, "from standing": the rocket is fired in the start circle
// (startDist from the flag, 2D), behind the line (lineDist negative before
// it) and at walking pace at most: a standing jump with some air strafe stays
// under it, a run does not.
#define OLY_WPN_START_RADIUS 64.0f
#define OLY_WPN_STAND_SPEED  160.0f   // 5 m/s

typedef enum {
    OLY_WPN_FIRE_OK,
    OLY_WPN_FIRE_AWAY,       // out of the start circle
    OLY_WPN_FIRE_PAST_LINE,  // on or past the line
    OLY_WPN_FIRE_MOVING      // faster than OLY_WPN_STAND_SPEED: a run-up
} olyWpnFire_t;

static ID_INLINE olyWpnFire_t OLY_WpnStandingFire(float startDist, float lineDist, float hspeed) {
    if (lineDist >= 0) {
        return OLY_WPN_FIRE_PAST_LINE;
    }
    if (startDist > OLY_WPN_START_RADIUS) {
        return OLY_WPN_FIRE_AWAY;
    }
    return hspeed > OLY_WPN_STAND_SPEED ? OLY_WPN_FIRE_MOVING : OLY_WPN_FIRE_OK;
}

// Double rocket high jump: what a rocket means, given the rockets already
// fired in this attempt, whether the player stands on the ground and how
// long ago (ms) the player last did. The first comes from the ground or right
// after a jump (graceMs), the second in the air; a third is a foul.
typedef enum {
    OLY_RJ2_FIRST,
    OLY_RJ2_SECOND,
    OLY_RJ2_NOT_FROM_GROUND,  // first rocket, too long after leaving the ground
    OLY_RJ2_SECOND_ON_GROUND, // second rocket from the ground
    OLY_RJ2_TOO_MANY
} olyRj2Fire_t;

static ID_INLINE olyRj2Fire_t OLY_DoubleRocketFire(int fired, qboolean onGround, int msSinceGround, int graceMs) {
    if (fired <= 0) {
        return (onGround || msSinceGround <= graceMs) ? OLY_RJ2_FIRST : OLY_RJ2_NOT_FROM_GROUND;
    }
    if (fired >= 2) {
        return OLY_RJ2_TOO_MANY;
    }
    return onGround ? OLY_RJ2_SECOND_ON_GROUND : OLY_RJ2_SECOND;
}

// Climbs (plasma climbs, grenade platform): where a climb stands. On the
// ground at the top (topZ, a standing origin height) it is done; back on the
// floor (near startZ) once it had got off it (peak OLY_CLIMB_OFF above) it
// fell. Ground at any other height is a ledge: the climb goes on.
#define OLY_CLIMB_OFF   64.0f
#define OLY_CLIMB_FLOOR 16.0f

typedef enum {
    OLY_CLIMB_ON,
    OLY_CLIMB_TOP,
    OLY_CLIMB_FELL
} olyClimb_t;

static ID_INLINE olyClimb_t OLY_ClimbCheck(qboolean onGround, float z, float startZ, float peak, float topZ) {
    if (!onGround) {
        return OLY_CLIMB_ON;
    }
    if (z >= topZ - 2) {
        return OLY_CLIMB_TOP;
    }
    if (peak >= startZ + OLY_CLIMB_OFF && z < startZ + OLY_CLIMB_FLOOR) {
        return OLY_CLIMB_FELL;
    }
    return OLY_CLIMB_ON;
}

// Plasma climb, ledges (O-43): the floor a player standing at height z is on
// (0: the ground at startZ; 1..levels: the floors, step apart, a standing
// origin height each), and the side of the hole that leads up from a floor:
// the next floor's hole, west (-1) on odd floors and east (+1) on even ones
// (tower.py pcl_hole).
static ID_INLINE int OLY_LedgeFloor(float z, float startZ, float step, int levels) {
    float f = (z - startZ) / step + 0.5f;
    int k = f <= 0 ? 0 : (int)f;

    return k > levels ? levels : k;
}

static ID_INLINE int OLY_LedgeHoleSide(int level) {
    return ((level + 1) & 1) ? -1 : 1;
}

// Grenade long jump: the jump over the line needs a grenade's push, during
// the flight or as it took off (boostTime, the last push's level time, 0:
// none; takeoffTime, the last time on the ground before the flight). A push
// lands in the frame before the player leaves the ground: 100 ms of slack.
static ID_INLINE qboolean OLY_BoostedJump(int boostTime, int takeoffTime) {
    return boostTime > 0 && boostTime >= takeoffTime - 100;
}

// Rocket and plasma circuit: on the ground in the striped strip, from
// stripFrom to stripTo units past the start line (lineDist).
static ID_INLINE qboolean OLY_InStrip(qboolean onGround, float lineDist, float stripFrom, float stripTo) {
    return onGround && lineDist >= stripFrom && lineDist <= stripTo;
}

// Rocket tunnel: the mark is the average speed, units in msec, in
// thousandths of a metre per second (32 units a metre). 0 for no time.
static ID_INLINE int OLY_AverageSpeedScore(float units, int msec) {
    if (msec <= 0 || units <= 0) {
        return 0;
    }
    return (int)((double)units * 1000000.0 / (32.0 * msec) + 0.5);
}

// O-33, combined and team events: their pure rules. Tests in
// tests/olympics_records_regression.c (TestTeamEvents).

// Teams for a team event of n players: none under 2, one team of 2 or 3
// (against the clock), else ceil(n/4) teams but at least 2: every team has 2
// to 4 players and sizes differ by one at most.
#define OLY_TEAM_MAX     4
#define OLY_MAX_TEAMS    16

static ID_INLINE int OLY_TeamCount(int n) {
    int k;

    if (n < 2) {
        return 0;
    }
    if (n <= 3) {
        return 1;
    }
    k = (n + OLY_TEAM_MAX - 1) / OLY_TEAM_MAX;
    k = k < 2 ? 2 : k;
    return k > OLY_MAX_TEAMS ? OLY_MAX_TEAMS : k;
}

// How many players team t (0-based) of k gets out of n: the first n % k
// teams one more.
static ID_INLINE int OLY_TeamSize(int n, int k, int t) {
    return k > 0 ? n / k + (t < n % k ? 1 : 0) : 0;
}

// Balanced teams: players with a personal best (pb[i], OLY_NO_SCORE for none)
// best first, then those without one in the order of rnd[i] (random draws,
// lowest first), dealt in snake order (1, 2, ..., k, k, ..., 1, 1, ...) into
// teams with room. teamOf[i] gets 1..k (0 when there are no teams). Returns k.
static ID_INLINE int OLY_FormTeams(const int *pb, const float *rnd, int n, qboolean higherIsBetter, int *teamOf) {
    int order[64], count[OLY_MAX_TEAMS];
    int k = OLY_TeamCount(n), i, j, t = 0, dir = 1;

    for (i = 0; i < n; i++) {
        teamOf[i] = 0;
    }
    if (!k || n > 64) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        order[i] = i;
    }
    // insertion sort: known PBs first, best first; then the rest by rnd
    for (i = 1; i < n; i++) {
        int cur = order[i];

        for (j = i; j > 0; j--) {
            int prev = order[j - 1];
            qboolean known = pb[cur] != OLY_NO_SCORE, prevKnown = pb[prev] != OLY_NO_SCORE;
            qboolean before;

            if (known != prevKnown) {
                before = known;
            } else if (known) {
                before = higherIsBetter ? pb[cur] > pb[prev] : pb[cur] < pb[prev];
            } else {
                before = rnd[cur] < rnd[prev];
            }
            if (!before) {
                break;
            }
            order[j] = prev;
        }
        order[j] = cur;
    }
    for (i = 0; i < k; i++) {
        count[i] = 0;
    }
    for (i = 0; i < n; i++) {
        while (count[t] >= OLY_TeamSize(n, k, t)) {
            // full: on along the snake (each end is taken twice in a row)
            if (dir > 0 && t == k - 1) {
                dir = -1;
            } else if (dir < 0 && t == 0) {
                dir = 1;
            } else {
                t += dir;
            }
        }
        teamOf[order[i]] = t + 1;
        count[t]++;
        if (dir > 0 && t == k - 1) {
            dir = -1;
        } else if (dir < 0 && t == 0) {
            dir = 1;
        } else {
            t += dir;
        }
    }
    return k;
}

// Medals for a team round, ranking best first (teammates share a mark):
// each person in the 1st, 2nd and 3rd team (by the team's best place) gets
// that medal. Bots take none, a team of bots only takes no place, and it
// takes two teams with a person in them and minPlayers people. team[i] 0
// is a team of one. Returns whether medals were given.
static ID_INLINE qboolean OLY_AssignTeamMedals(const int *team, const qboolean *bot, int n, qboolean complete,
                                               int minPlayers, int *medal) {
    int placeOf[OLY_MAX_TEAMS + 1];
    int i, j, people = 0, teams = 0, place = 0;

    for (i = 0; i < n; i++) {
        medal[i] = 0;
        people += !bot[i];
    }
    for (i = 0; i <= OLY_MAX_TEAMS; i++) {
        placeOf[i] = -1;
    }
    // teams with a person in them
    for (i = 0; i < n; i++) {
        qboolean seen = qfalse, human = qfalse;

        for (j = 0; j < i && !seen; j++) {
            seen = team[i] > 0 && team[j] == team[i];
        }
        if (seen) {
            continue;
        }
        for (j = i; j < n; j++) {
            if ((j == i || (team[i] > 0 && team[j] == team[i])) && !bot[j]) {
                human = qtrue;
            }
        }
        teams += human;
    }
    if (!complete || people < minPlayers || teams < 2) {
        return qfalse;
    }
    for (i = 0; i < n; i++) {
        int t = team[i] > 0 && team[i] <= OLY_MAX_TEAMS ? team[i] : 0;
        qboolean human = qfalse;

        if (t && placeOf[t] >= 0) {
            medal[i] = bot[i] ? 0 : placeOf[t];
            continue;
        }
        for (j = i; j < n; j++) {
            if ((j == i || (t && team[j] == t)) && !bot[j]) {
                human = qtrue;
            }
        }
        if (!human || place >= 3) {
            if (t) {
                placeOf[t] = 0;
            }
            continue;
        }
        place++;
        if (t) {
            placeOf[t] = place;
        }
        medal[i] = bot[i] ? 0 : place;
    }
    return qtrue;
}

// Pentathlon: the five legs, and the points each leg's mark is worth,
// decathlon style: 1000 * (d / |ref - zero|)^(quarters / 4), d how much
// better than zero the mark is. Marks in thousandths of the event's unit.
#define OLY_PENTATHLON_LEGS "longjump hurdles circlejump flickrail rjlong"
#define OLY_PENTATHLON_NUM  5

typedef struct {
    const char *event;
    qboolean higherIsBetter;
    int zero;      // the mark worth 0 points
    int ref;       // the mark worth 1000
    int quarters;  // the exponent, in quarters
} olyPointsRow_t;

static const olyPointsRow_t olyPentathlonTable[OLY_PENTATHLON_NUM] = {
    {"longjump", qtrue, 2000, 8000, 6},
    {"hurdles", qfalse, 16000, 8000, 7},
    {"circlejump", qtrue, 3000, 9000, 6},
    {"flickrail", qfalse, 40000, 10000, 5},
    {"rjlong", qtrue, 2000, 14000, 5},
};

static ID_INLINE int OLY_Points(const olyPointsRow_t *row, int score) {
    double x, root, p = 1.0;
    int q;

    if (!row || score == OLY_NO_SCORE || row->ref == row->zero) {
        return 0;
    }
    x = (double)(row->higherIsBetter ? score - row->zero : row->zero - score) / fabs((double)(row->ref - row->zero));
    if (x <= 0) {
        return 0;
    }
    root = sqrt(sqrt(x));
    for (q = 0; q < row->quarters; q++) {
        p *= root;
    }
    return (int)(1000.0 * p + 1e-6);
}

static ID_INLINE const olyPointsRow_t *OLY_PentathlonRow(const char *event) {
    int i;

    for (i = 0; i < OLY_PENTATHLON_NUM; i++) {
        if (!Q_stricmp(olyPentathlonTable[i].event, event)) {
            return &olyPentathlonTable[i];
        }
    }
    return NULL;
}

// Relay: who runs leg `leg` of a team of `size` (in leg order): the legs go
// round the team, so in a team smaller than the others the first runners run
// again. -1 for no one.
static ID_INLINE int OLY_RelayRunner(int leg, int size) {
    return size > 0 && leg >= 0 ? leg % size : -1;
}

// Team time trial: the time counts at the m-th member in. A try can still
// make it while finished + still able (running, or waiting within the start
// window) reach m.
static ID_INLINE qboolean OLY_TeamTrialAlive(int finished, int able, int m) {
    return finished + able >= m;
}

// O-34, targets: the proximity fuse and who sees a client's targets.
//
// A rocket or grenade goes off on a target it passes within the target's
// size of. In a frame the missile goes from `from` to `to` while the target
// goes from centreFrom to centreTo; in the target's frame the missile moves
// from from - centreFrom to to - centreTo, a segment tested like a shot. On
// a hit *frac is how far along the frame (0 to 1) the missile reaches it.
static ID_INLINE qboolean OLY_FuseHit(const float *from, const float *to, const float *centreFrom,
                                      const float *centreTo, int shape, float size, float *frac) {
    float a[3], dir[3], zero[3] = {0, 0, 0}, len, d;
    int i;

    for (i = 0; i < 3; i++) {
        a[i] = from[i] - centreFrom[i];
        dir[i] = (to[i] - centreTo[i]) - a[i];
    }
    len = (float)sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (len < 0.001f) {
        *frac = 0;
        return OLY_SplashDist(a, zero, shape, size) <= 0;
    }
    for (i = 0; i < 3; i++) {
        dir[i] /= len;
    }
    if (!OLY_ShotHits(a, dir, len, zero, shape, size, &d)) {
        return qfalse;
    }
    *frac = d / len;
    return qtrue;
}

// Who sees a client's targets. The server sends an entity flagged
// SVF_CLIENTMASK to the viewers whose view (playerState clientNum) is in its
// mask: the owner, and every spectator following the owner. It stops with
// an error for a view of client 32 or more, so a server with more slots
// keeps SVF_SINGLECLIENT: only the owner sees them there (a spectator's
// SVF_SINGLECLIENT entities are the ones addressed to the spectator).
typedef enum {
    OLY_TVIS_ALL,     // anyone's target (owner -1): everyone sees it
    OLY_TVIS_MASK,    // the owner and their followers (SVF_CLIENTMASK, 1 << owner)
    OLY_TVIS_SINGLE   // the owner alone (SVF_SINGLECLIENT)
} olyTargetVis_t;

#define OLY_TVIS_MASK_CLIENTS 32

static ID_INLINE int OLY_TargetVis(int owner, int maxClients) {
    if (owner < 0) {
        return OLY_TVIS_ALL;
    }
    return maxClients <= OLY_TVIS_MASK_CLIENTS && owner < OLY_TVIS_MASK_CLIENTS ? OLY_TVIS_MASK : OLY_TVIS_SINGLE;
}

// Whether a viewer gets a target of owner's with visibility vis, as the
// server's snapshot decides (sv_snapshot.c): viewer is the viewer's client
// number, view the client their view is (themselves, or the player a
// spectator follows), spectator whether the view is a spectator's.
static ID_INLINE qboolean OLY_TargetSeenBy(int vis, int owner, int viewer, int view, qboolean spectator) {
    switch (vis) {
    case OLY_TVIS_ALL:
        return qtrue;
    case OLY_TVIS_MASK:
        return view == owner;
    default:
        return spectator ? viewer == owner : view == owner;
    }
}

// O-39: the solo view. An event's .view flags, for the length of its round:
// each player sees only themselves, and a spectator following a player sees
// what that player sees.
#define OLY_VIEW_SOLO_PLAYERS 1  // others' player entities and their events (steps, fire and pain sounds, spawn flash)
#define OLY_VIEW_SOLO_SHOTS   2  // others' shots: rail and LG beams, impacts, missiles and their explosions
#define OLY_VIEW_SOLO         (OLY_VIEW_SOLO_PLAYERS | OLY_VIEW_SOLO_SHOTS)

// The client mask of an entity of owner's under the solo view (when
// OLY_TargetVis gives OLY_TVIS_MASK): the owner's view, which is the owner
// and every spectator following them, and the free spectators (freeViewers,
// a bit per client: spectators following nobody see everyone). notOwner: a
// player's own event (a footstep, a shot's sound) sent to the others; the
// owner and the followers have it from the playerState already.
static ID_INLINE unsigned int OLY_SoloMask(int owner, unsigned int freeViewers, qboolean notOwner) {
    unsigned int own = (owner >= 0 && owner < OLY_TVIS_MASK_CLIENTS) ? 1u << owner : 0;

    return notOwner ? freeViewers & ~own : freeViewers | own;
}

// Whether a viewer gets an entity of owner's under the solo view, as the
// server's snapshot decides (sv_snapshot.c): vis from OLY_TargetVis, mask
// from OLY_SoloMask; viewer, view and spectator as in OLY_TargetSeenBy.
// Over 32 slots (OLY_TVIS_SINGLE) the entity goes to the owner alone, and a
// player's own event to nobody (the owner has it from the playerState).
static ID_INLINE qboolean OLY_SoloSeenBy(int vis, unsigned int mask, int owner, qboolean notOwner, int viewer,
                                         int view, qboolean spectator) {
    switch (vis) {
    case OLY_TVIS_ALL:
        return qtrue;
    case OLY_TVIS_MASK:
        return view >= 0 && view < OLY_TVIS_MASK_CLIENTS && ((mask >> view) & 1u);
    default:
        return !notOwner && OLY_TargetSeenBy(OLY_TVIS_SINGLE, owner, viewer, view, spectator);
    }
}

// O-35: the health an attempt starts with: the event's loadout (100 when it
// sets none), never over the player's max health (a handicap lowers it; more
// would tick down during the attempt). maxHealth 0 or less: no cap.
static ID_INLINE int OLY_LoadoutHealth(int loadoutHealth, int maxHealth) {
    int health = loadoutHealth > 0 ? loadoutHealth : 100;

    return maxHealth > 0 && health > maxHealth ? maxHealth : health;
}

// O-37: whether armour over max health ticks down this second (the caller
// has seen it is over). During an Olympics attempt the loadout's armour
// does not: only damage takes it, so an attempt ends under the rules it
// started with. Armour over the loadout (or anywhere else) still does.
static ID_INLINE qboolean OLY_ArmorDecays(qboolean attempt, int armor, int loadoutArmor) {
    return !attempt || armor > loadoutArmor;
}

// O-40: the Olympics scoreboard. Under Olympics the server answers a
// client's "score" with the race scores and, for that client only, one more
// command, olyboard "<board>", which the cgame draws instead of the race
// scoreboard (CG_OlympicsParseBoard, cg_olympics.h). It costs nothing
// while nobody holds TAB. The board, fields split by backslashes:
//   1\flags\record\recordName\legs\curLeg\row\row...
// flags: OLY_BOARD_TEAMS (a team event: rows have their team, there are no
// PBs), OLY_BOARD_UNVERIFIED (the record is from the unverified stores) and
// OLY_BOARD_REVIEW (O-53: the record is under review).
// record: the server record in thousandths, or "-". legs: a combined
// event's legs (each row then has that many points), 0 for none; curLeg the
// one under way (0-based; legs at the combined event's own podium).
// A row: "place client mark pb team medal [points...] [name]", ranked best
// first: place 1.. (in a team event the team's), 0 with no mark yet;
// client -1 for someone who left (then the name, the rest of the row, says
// who); mark and pb in thousandths, or "-"; team 0 or the team; medal 0, or
// 1 to 3 at the podium when medals were given.
// A server command is cut at MAX_STRING_CHARS: rows that would not fit in
// OLY_BOARD_SIZE are left out.
#define OLY_BOARD_VERSION    1
#define OLY_BOARD_MAX_ROWS   32
#define OLY_BOARD_MAX_LEGS   5
#define OLY_BOARD_TEAMS      1
#define OLY_BOARD_UNVERIFIED 2
#define OLY_BOARD_REVIEW     4  // O-53: the record is flagged, under review (oly_review)
#define OLY_BOARD_SIZE       1000

typedef struct {
    int place;
    int client;
    int mark;
    int pb;
    int team;
    int medal;
    int points[OLY_BOARD_MAX_LEGS];
    const char *name;  // client -1 only
} olyBoardRow_t;

// A name for the board: no backslash (it splits the fields), no quote (the
// command quotes the board), no ';' and no line break.
static ID_INLINE void OLY_BoardText(char *out, int size, const char *in) {
    int n = 0;

    for (; in && *in && n < size - 1; in++) {
        char c = *in;

        out[n++] = c == '\\' || c == '"' || c == ';' || c == '\n' || c == '\r' ? '\'' : c;
    }
    out[n] = '\0';
}

static ID_INLINE void OLY_BoardScore(char *out, int size, int score) {
    if (score == OLY_NO_SCORE) {
        Q_strncpyz(out, "-", size);
    } else {
        Com_sprintf(out, size, "%d", score);
    }
}

static ID_INLINE void OLY_FormatBoardHeader(char *out, int size, int flags, int record, const char *recordName,
                                            int legs, int curLeg) {
    char rec[16], name[40];

    OLY_BoardScore(rec, sizeof(rec), record);
    OLY_BoardText(name, sizeof(name), record == OLY_NO_SCORE ? "" : recordName);
    if (legs < 0 || legs > OLY_BOARD_MAX_LEGS) {
        legs = 0;
    }
    Com_sprintf(out, size, "%d\\%d\\%s\\%s\\%d\\%d", OLY_BOARD_VERSION, flags, rec, name, legs, curLeg);
}

// Adds a row to a board; qfalse, and the board as it was, when it does not fit.
static ID_INLINE qboolean OLY_AppendBoardRow(char *out, int size, const olyBoardRow_t *row, int legs) {
    char buf[192], mark[16], pb[16], name[40];
    int i, len = (int)strlen(out);

    OLY_BoardScore(mark, sizeof(mark), row->mark);
    OLY_BoardScore(pb, sizeof(pb), row->pb);
    Com_sprintf(buf, sizeof(buf), "\\%d %d %s %s %d %d", row->place, row->client < 0 ? -1 : row->client, mark, pb,
                row->team, row->medal);
    for (i = 0; i < legs && i < OLY_BOARD_MAX_LEGS; i++) {
        Q_strcat(buf, sizeof(buf), va(" %d", row->points[i]));
    }
    if (row->client < 0) {
        OLY_BoardText(name, sizeof(name), row->name);
        Q_strcat(buf, sizeof(buf), va(" %s", name));
    }
    if (len + (int)strlen(buf) >= size) {
        return qfalse;
    }
    Q_strcat(out, size, buf);
    return qtrue;
}

// The places of a ranking, best first: rows with no mark (mark[i]
// OLY_NO_SCORE) get 0, the others 1, 2, 3... as the podium ranks them; in a
// team event (team[i] > 0) teammates share their team's place, and the
// places count teams.
static ID_INLINE void OLY_BoardPlaces(const int *mark, const int *team, int n, int *place) {
    int i, j, next = 0;

    for (i = 0; i < n; i++) {
        place[i] = 0;
        if (mark[i] == OLY_NO_SCORE) {
            continue;
        }
        if (team && team[i] > 0) {
            for (j = 0; j < i && !place[i]; j++) {
                if (team[j] == team[i]) {
                    place[i] = place[j];
                }
            }
            if (place[i]) {
                continue;
            }
        }
        place[i] = ++next;
    }
}

// O-51, bot pilots for every event: air strafing. A move adds at most
// accel * wishSpeed * frameSec along the wish, and only while the
// velocity's part along it is under wishSpeed (PM_Accelerate). The most
// speed comes from wishing at this angle (degrees) off the velocity, so
// that part stays one step under wishSpeed: a player's strafe jump. Slower
// than that, straight along it (0). Both presets strafe this way in the air
// with forward and a side key (accelerate 1, the run's wish speed).
static ID_INLINE float OLY_BotStrafeAngle(float speed, float wishSpeed, float accel, float frameSec) {
    float keep = wishSpeed - accel * wishSpeed * frameSec;

    if (keep <= 0) {
        return 90.0f;
    }
    if (speed <= keep) {
        return 0.0f;
    }
    return (float)(acos(keep / speed) * 180.0 / M_PI);
}

// O-51: the view yaw that sends a move of forward and a side key (rightmove
// side * 127, side 1 or -1) along wishYaw: the two keys wish 45 degrees off
// the view, to the side key's side.
static ID_INLINE float OLY_BotStrafeView(float wishYaw, int side) {
    return wishYaw + 45.0f * (side > 0 ? 1 : -1);
}

// O-51: one command of a strafe-jump run toward wantYaw (degrees), from the
// horizontal velocity v and whether the player stands on the ground. On the
// ground: jump, facing the way. In the air: forward and a side key, the wish
// at the strafe angle off the velocity (no gain past cap: then at right
// angles, turning only), on the side of wantYaw when the velocity is more
// than a degree and a half off it, else on alternate sides frame by frame
// (frame: any count that steps each command) so the run stays straight.
// Jump is let go in the air, so a landing jumps again in Quake 3's movement.
typedef struct {
    int forward, right, up;
    float yaw;
} olyBotKeys_t;

static ID_INLINE void OLY_BotStrafeHop(const float *v, qboolean onGround, float wantYaw, float cap, float wishSpeed,
                                       float frameSec, int frame, olyBotKeys_t *k) {
    float speed = (float)sqrt(v[0] * v[0] + v[1] * v[1]), velYaw, err, a;
    int side;

    k->forward = 127;
    k->right = 0;
    k->up = 0;
    k->yaw = wantYaw;
    if (onGround) {
        k->up = 127;
        return;
    }
    if (speed < 1.0f) {
        return;
    }
    velYaw = (float)(atan2(v[1], v[0]) * 180.0 / M_PI);
    err = AngleNormalize180(wantYaw - velYaw);
    a = speed > cap ? 90.0f : OLY_BotStrafeAngle(speed, wishSpeed, 1.0f, frameSec);
    if (a <= 0) {
        return;  // under the wish speed: straight at it
    }
    side = err > 1.5f ? 1 : (err < -1.5f ? -1 : ((frame & 1) ? 1 : -1));
    k->right = -127 * side;
    k->yaw = OLY_BotStrafeView(velYaw + side * a, -side);
}

// O-51, grenade jumps: a grenade's height t seconds on, from height z going
// up at vz, under gravity, bouncing on a floor at floorZ (G_BounceMissile:
// each bounce keeps 0.65 of the speed).
#define OLY_GRENADE_BOUNCE 0.65f

static ID_INLINE float OLY_BotBounceZ(float z, float vz, float floorZ, float gravity, float t) {
    int n;

    if (gravity <= 0) {
        return z + vz * t;
    }
    for (n = 0; n < 32 && t > 0; n++) {
        float d = vz * vz + 2 * gravity * (z - floorZ), s;

        s = (vz + (float)sqrt(d > 0 ? d : 0)) / gravity;  // until it is back on the floor
        if (s >= t) {
            return z + vz * t - gravity / 2 * t * t;
        }
        t -= s;
        vz = -(vz - gravity * s) * OLY_GRENADE_BOUNCE;
        z = floorZ;
    }
    return floorZ;
}

// O-51: how long (seconds) before a grenade goes off the jump must start so
// the player is rise units up when it does: the first time a jump of
// jumpVel gets that high, 0 for none (rise 0 or less), -1 when out of reach.
static ID_INLINE float OLY_BotJumpLead(float rise, float jumpVel, float gravity) {
    float d;

    if (rise <= 0) {
        return 0;
    }
    d = jumpVel * jumpVel - 2 * gravity * rise;
    if (gravity <= 0 || d < 0) {
        return -1;
    }
    return (jumpVel - (float)sqrt(d)) / gravity;
}

// O-51, slick floors (ice): the wish yaw (*yaw) and forward move (returned,
// 0 to 127) that bring the horizontal velocity v to want as fast as a move
// of frameSec can (accelerate 1 at wishSpeed, as on slick ground): wish
// along their difference, and only as much of the move as it needs.
static ID_INLINE int OLY_BotSlickSteer(const float *v, const float *want, float wishSpeed, float frameSec,
                                       float *yaw) {
    float dx = want[0] - v[0], dy = want[1] - v[1], d = (float)sqrt(dx * dx + dy * dy);
    float step = wishSpeed * frameSec;
    int move;

    if (d < 1.0f || step <= 0) {
        return 0;
    }
    *yaw = (float)(atan2(dy, dx) * 180.0 / M_PI);
    move = (int)(127.0f * d / step);
    return move > 127 ? 127 : (move < 1 ? 1 : move);
}

#endif
