#ifndef G_OLYMPICS_FAIR_H
#define G_OLYMPICS_FAIR_H

// Olympics fair play (O-53): marks are never rejected by the game. A mark
// that looks odd is saved and ranked like any other, with flags saying why
// it looks odd; boards show it "under review" until an admin clears it
// (oly_review ok) or sets it aside (oly_review reject, reversible). Players
// are creative and valid physics exploits must count: flags only ask a
// human to look.
//
// This header is pure data and pure functions (no traps): the flag names,
// the per-event thresholds, the run log format and the review commands'
// argument rules. The game side is g_olympics_fair.c; the codec is
// g_olympics_runlog.c, which the regression test links on its own.
// Needs q_shared.h.

// Flags of a mark (a bit each). The identity ones say who made it (Steam
// verified or not, cl_guid); the others ask for a review.
#define OLYF_UNVERIFIED      0x0001  // Steam id not verified (oly_requireSteamAuth 0)
#define OLYF_GUID            0x0002  // no Steam id: keyed by cl_guid, which a client can fake
#define OLYF_SPEED_OVER_BAND 0x0004  // horizontal speed above the event's band
#define OLYF_HEIGHT_OVER_BAND 0x0008 // rose higher above the start than the event's band
#define OLYF_SCORE_OVER_BAND 0x0010  // a mark above the event's band (higher is better)
#define OLYF_TIME_BELOW_FLOOR 0x0020 // a time below the event's floor (lower is better)
#define OLYF_TELEPORT_JUMP   0x0040  // moved further in one step than its speed allows, with no teleporter
#define OLYF_LAG_BURST       0x0080  // commands bunched, a long gap, or clamped times during the run
#define OLYF_CHEATS          0x0100  // noclip, god or notarget during the run, or timescale not 1
#define OLYF_RESIM_MISMATCH  0x0200  // replaying the run's input log did not reproduce it
#define OLYF_TEST            0x0400  // planted by oly_testFlag (tests only)
#define OLYF_NUM             11

#define OLYF_IDENTITY (OLYF_UNVERIFIED | OLYF_GUID)
#define OLYF_REVIEW   (~OLYF_IDENTITY & ((1 << OLYF_NUM) - 1))

static const char *const olyFlagNames[OLYF_NUM] = {
    "unverified", "guid", "speed_over_band", "height_over_band", "score_over_band", "time_below_floor",
    "teleport_jump", "lag_burst", "cheats_cvar", "resim_mismatch", "test",
};

// A flag bit by its name, or 0.
static ID_INLINE int OLYF_FlagByName(const char *name) {
    int i;

    for (i = 0; name && i < OLYF_NUM; i++) {
        if (!strcmp(name, olyFlagNames[i])) {
            return 1 << i;
        }
    }
    return 0;
}

// "speed_over_band lag_burst" (no identity flags unless identity), into out.
static ID_INLINE void OLYF_FlagList(int flags, qboolean identity, char *out, int size) {
    int i;

    if (size <= 0) {
        return;
    }
    out[0] = '\0';
    for (i = 0; i < OLYF_NUM; i++) {
        if (!(flags & (1 << i)) || (!identity && ((1 << i) & OLYF_IDENTITY))) {
            continue;
        }
        if (out[0]) {
            Q_strcat(out, size, " ");
        }
        Q_strcat(out, size, olyFlagNames[i]);
    }
}

// The thresholds. Bands are well above what the best players reach (the
// bots' marks, in smoke.sh's table, and the fixed-step simulation in
// tests/olympics_fixedstep_regression.c are far below): a flag asks for a
// look, it never removes a mark. 0: no check.
typedef struct {
    const char *event;    // "*": every event not listed
    float maxSpeedVQ3;    // u/s, horizontal, at any point of the run
    float maxSpeedCPM;
    float maxRise;        // u above where the run started
    int scoreMax;         // higher is better: a mark above this (score units: mm, mm/s, points)
    int scoreFloor;       // lower is better: a time below this (ms); and from the station, its length
                          // at the band's speed (OLYF_TimeFloor)
    qboolean resim;       // a pure movement event: the run log is replayed to check the mark
} olyFairRule_t;

static const olyFairRule_t olyFairRules[] = {
    // movement on the ground and in the air, no weapon, no pads
    {"longjump", 1300, 1700, 160, 30000, 0, qtrue},
    {"strafe", 1300, 1700, 160, 0, 0, qtrue},           // the mark is the top speed: the speed band is its band
    {"strafejump", 1300, 1700, 200, 0, 0, qtrue},
    {"circlejump", 1000, 1300, 160, 15000, 0, qtrue},
    {"rampjump", 1300, 1700, 0, 30000, 0, qtrue},
    {"drop", 1300, 1700, 0, 0, 5000, qtrue},           // O-59: 8 domes in time; the falls alone take 4.6 s
    {"platforms", 1300, 1700, 0, 0, 0, qtrue},
    {"timetrial", 1300, 1700, 0, 0, 0, qtrue},
    {"sprint", 1300, 1700, 0, 0, 0, qtrue},
    {"hurdles", 1300, 1700, 0, 0, 0, qtrue},
    {"run", 1300, 1700, 0, 0, 0, qtrue},
    {"bhopcurve", 1300, 1700, 0, 0, 0, qtrue},
    {"slalom", 1300, 1700, 0, 0, 0, qtrue},
    {"obstacles", 1300, 1700, 0, 0, 0, qtrue},
    {"iceline", 1300, 1700, 0, 0, 0, qtrue},
    {"icecircuit", 1300, 1700, 0, 0, 0, qtrue},
    {"slidelap", 1800, 1800, 0, 0, 20000, qtrue},     // slide floor to 1100 u/s (O-44b); 1278 m at 1800 u/s: 22.7 s
    // O-57: gravity down 2430 u of ice; bobsim's bots and strafers top out at 1200-1330 u/s and run 24-31 s
    // (718 m). Nothing rises above the start box but a jump in it.
    {"bobsleigh", 2000, 2000, 128, 0, 15000, qtrue},
    {"halfpipe", 2500, 2500, 0, 75000, 0, qtrue},     // O-55: slidesim's best pumping 53 m, its bot about 37 m
    // jump pads and trampolines throw players: speed and height come from the pads
    {"padjump", 2500, 2500, 0, 120000, 0, qtrue},
    {"trampoline", 2500, 2500, 0, 10, 0, qtrue},       // 10 points at most
    // weapons push: wide bands, no replay (their pushes are in the log, not checked)
    {"rjhigh", 2500, 2500, 0, 30000, 0, qfalse},
    {"bfgtube", 3000, 3000, 0, 0, 8000, qfalse},     // O-58: 758 m of tube at 3000 u/s: 8.1 s
    // O-56: 8 stacked rockets push 8 x 500 u/s (VQ3) or 8 x 550 (CPM) at most: the wall's exit speed (mm/s) and,
    // straight up from the ramp's climb (about 500 u/s), 15000 u (469 m) at most
    {"stackwall", 4400, 4800, 0, 140000, 0, qfalse},
    {"stackramp", 4400, 4800, 0, 480000, 0, qfalse},
    {"*", 3000, 3000, 0, 0, 0, qfalse},
};

#define OLYF_NUM_RULES ((int)(sizeof(olyFairRules) / sizeof(olyFairRules[0])))

// Timing anomalies (lag_burst) and position jumps (teleport_jump), for every event.
#define OLYF_LAG_GAP_MS     250   // a command this long after the one before
#define OLYF_LAG_BURST_MS   250   // this much command time moved in one server frame
#define OLYF_TELEPORT_SLACK 64.0f // units a step may move beyond its speed (steps up, pushes, rounding)
// The replay: where it stops comparing, and how much work a server frame does.
#define OLYF_RESIM_TOLERANCE 0.5f // units (and u/s) between the replay and the run at each check
#define OLYF_RESIM_PER_FRAME 384  // commands replayed per server frame

// The rule for an event (the "*" row when it has none).
static ID_INLINE const olyFairRule_t *OLYF_Rule(const char *event) {
    int i;

    for (i = 0; event && i < OLYF_NUM_RULES - 1; i++) {
        if (!strcmp(olyFairRules[i].event, event)) {
            return &olyFairRules[i];
        }
    }
    return &olyFairRules[OLYF_NUM_RULES - 1];
}

// What a run did, as the server saw it.
typedef struct {
    float maxSpeed;      // horizontal, u/s
    float maxRise;       // u above the start
    int teleports;       // position jumps with no teleporter
    int lagEvents;       // gaps, bursts, clamped times
    qboolean cheats;     // noclip, god, notarget, timescale
} olyRunStats_t;

// The flags a mark gets from its run, the event's rule and its physics.
// higherIsBetter and score as the event keeps them; stationLength: the
// straight distance from start to finish (0: none), for the time floor.
static ID_INLINE int OLYF_Evaluate(const olyFairRule_t *rule, qboolean cpm, qboolean higherIsBetter, int score,
                                   float stationLength, const olyRunStats_t *run) {
    float maxSpeed = cpm ? rule->maxSpeedCPM : rule->maxSpeedVQ3;
    int flags = 0;

    if (maxSpeed > 0 && run->maxSpeed > maxSpeed) {
        flags |= OLYF_SPEED_OVER_BAND;
    }
    if (rule->maxRise > 0 && run->maxRise > rule->maxRise) {
        flags |= OLYF_HEIGHT_OVER_BAND;
    }
    if (higherIsBetter && rule->scoreMax > 0 && score > rule->scoreMax) {
        flags |= OLYF_SCORE_OVER_BAND;
    }
    if (!higherIsBetter && score >= 0) {
        int floor = rule->scoreFloor;

        // no run covers the station's length faster than the band's speed
        if (stationLength > 0 && maxSpeed > 0 && (int)(1000.0f * stationLength / maxSpeed) > floor) {
            floor = (int)(1000.0f * stationLength / maxSpeed);
        }
        if (floor > 0 && score < floor) {
            flags |= OLYF_TIME_BELOW_FLOOR;
        }
    }
    if (run->teleports > 0) {
        flags |= OLYF_TELEPORT_JUMP;
    }
    if (run->lagEvents > 0) {
        flags |= OLYF_LAG_BURST;
    }
    if (run->cheats) {
        flags |= OLYF_CHEATS;
    }
    return flags;
}

/*
Run logs (O-53): a run's input, kept next to the records for a mark that
made a top 10 or was flagged, so an admin (and the server's replay) can see
how it was made.

  olympics/runs/<pool>/<key>/<id>.run   (pool: verified, unverified, guid)

Binary, little endian, at most OLYRL_MAX_FILE bytes:
  header   "OQLRUN" version(u16) payloadLen(u32) crc32(u32) of the payload
  payload  key (u8 length, bytes), id (u64), pool (u8), score (i32), flags (u32),
           fixed step ms (i32), trace mask (i32), truncated (u8),
           start state: word count (u16), playerState_t as 32-bit words,
           records until the end:
    CMD   1, dt (varint, ms after the last command, the first after the
          start state's commandTime), mask (u8), then what the mask has:
          0x01..0x04 angles[0..2] (i16), 0x08 buttons (varint),
          0x10 forward, right, up (i8 x3), 0x20 weapon, weaponPrimary, fov (u8 x3)
    SYNC  2, what the server changed between two moves (a push, a teleport,
          a respawn, a freeze), as OLYRL_SYNC_WORDS 32-bit words (olyRunSync_t)
    CHECK 3, origin and velocity after the move (f32 x6), every
          OLYRL_CHECK_EVERY commands and after the last
A truncated log (the run went on past the size) still has its beginning.
*/

// A run log's directory from its key (olympics/runs/<pool>/<dir>): the key's
// characters where a file name takes them, the others as '_', and then the
// key's hash (also when it is cut short), so no key reaches outside the
// directory and two keys never share one.
static ID_INLINE void OLYF_KeyDir(const char *key, char *out, int size) {
    unsigned h = 2166136261u;
    qboolean changed = qfalse;
    int i, n = 0;

    for (i = 0; key[i]; i++) {
        h = (h ^ (unsigned char)key[i]) * 16777619u;
    }
    for (i = 0; key[i] && n < size - 10; i++) {
        char c = key[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
              c == '@' || c == '~' || c == '#' || c == '.')) {
            c = '_';
            changed = qtrue;
        }
        if (c == '.' && (n == 0 || out[n - 1] == '.')) {
            c = '_';  // no ".." and no hidden directories
            changed = qtrue;
        }
        out[n++] = c;
    }
    out[n] = '\0';
    if (changed || key[i] || !n) {
        char tail[16];

        Com_sprintf(tail, sizeof(tail), "-%08x", h);
        Q_strcat(out, size, tail);
    }
}

#define OLYRL_MAGIC       "OQLRUN"
#define OLYRL_VERSION     1
#define OLYRL_HEADER      16
#define OLYRL_MAX_FILE    65536
#define OLYRL_CHECK_EVERY 16
#define OLYRL_MAX_PS_WORDS 1024

#define OLYRL_CMD   1
#define OLYRL_SYNC  2
#define OLYRL_CHECK 3

// What the server may change between two moves, all the movement reads.
typedef struct {
    int commandTime, pm_type, pm_flags, pm_time;
    float origin[3], velocity[3];
    int weaponTime, gravity, speed;
    int delta_angles[3];
    int groundEntityNum, movementDir, eFlags, weapon, weaponstate;
    float viewangles[3];
    int jumpTime, doubleJumped, crouchTime, crouchSlideTime;
    int health;
} olyRunSync_t;

#define OLYRL_SYNC_WORDS ((int)(sizeof(olyRunSync_t) / 4))

typedef struct {
    char key[128];
    uint64_t id;
    int pool;
    int score;
    int flags;
    int fixedMsec;
    int tracemask;
    qboolean truncated;
    int psWords;
    const byte *psData;   // into the decoded buffer
    const byte *records;  // the records, and their length
    int recordsLen;
} olyRunHeader_t;

// One record, as the reader gives it.
typedef struct {
    int type;
    usercmd_t cmd;       // CMD: the command, serverTime absolute
    olyRunSync_t sync;   // SYNC
    float check[6];      // CHECK: origin, velocity
} olyRunRecord_t;

// The writer: a buffer the game fills as the run goes.
typedef struct {
    byte buf[OLYRL_MAX_FILE];
    int len;             // bytes in buf, header included
    int recStart;        // where the records start
    int truncatedAt;     // the offset of the truncated flag
    qboolean full;
    int numCmds;
    usercmd_t last;      // the last command written (deltas)
} olyRunWriter_t;

// g_olympics_runlog.c
unsigned OLYRL_Crc32(const byte *data, int len);
void OLYRL_Begin(olyRunWriter_t *w, const playerState_t *start, int fixedMsec, int tracemask);
qboolean OLYRL_Cmd(olyRunWriter_t *w, const usercmd_t *cmd);
qboolean OLYRL_Sync(olyRunWriter_t *w, const olyRunSync_t *sync);
qboolean OLYRL_Check(olyRunWriter_t *w, const vec3_t origin, const vec3_t velocity);
// The file: header, the mark's fields, the start state and records; its length, or 0.
int OLYRL_Finish(const olyRunWriter_t *w, const char *key, uint64_t id, int pool, int score, int flags, byte *out,
                 int size);
// Reads a file's header (and checks it all: magic, version, sizes, checksum); qfalse if it is not a run log.
qboolean OLYRL_Open(const byte *data, int len, olyRunHeader_t *h);
// The next record at *pos (from 0) into rec; qfalse at the end or on a bad record (*bad set).
qboolean OLYRL_Next(const olyRunHeader_t *h, int *pos, usercmd_t *last, olyRunRecord_t *rec, qboolean *bad);
void OLYRL_SyncFromPS(olyRunSync_t *s, const playerState_t *ps);
void OLYRL_SyncToPS(const olyRunSync_t *s, playerState_t *ps);

/*
oly_review (O-53), for admins and the server console:
  oly_review list [<event>] [<pool>]      the flagged marks on this map's boards
  oly_review ok <event> <rank> [<pool>]   clear a mark's review flags
  oly_review reject <event> <rank> [<pool>]  set a mark aside (it leaves the board)
  oly_review rejected [<event>] [<pool>]  the marks set aside
  oly_review restore <event> <n> [<pool>] put a mark set aside back
Arguments are checked against fixed lists: an event name from the tables, a
rank of 1 to 10 (or n of 1 to 32), a pool word. No other text reaches a path
or a file.
*/
typedef enum {
    OLYRV_BAD,
    OLYRV_LIST,
    OLYRV_OK,
    OLYRV_REJECT,
    OLYRV_REJECTED,
    OLYRV_RESTORE
} olyReviewOp_t;

typedef struct {
    olyReviewOp_t op;
    char event[32];   // "" for all
    int rank;         // 1-based
    int pool;         // -1: the server's default
} olyReviewArgs_t;

#define OLYRV_MAX_RANK     10
#define OLYRV_MAX_REJECTED 32

static const char *const olyPoolWords[3] = {"verified", "unverified", "guid"};

// Parses oly_review's arguments (argv[0] is the op). isEvent says whether a
// word is an event name with records. qfalse (op OLYRV_BAD) on anything else.
static ID_INLINE qboolean OLYRV_Parse(int argc, const char *const *argv, qboolean (*isEvent)(const char *name),
                                      olyReviewArgs_t *out) {
    static const struct {
        const char *word;
        olyReviewOp_t op;
        qboolean needsEvent, needsRank;
    } ops[] = {
        {"list", OLYRV_LIST, qfalse, qfalse},     {"ok", OLYRV_OK, qtrue, qtrue},
        {"reject", OLYRV_REJECT, qtrue, qtrue},   {"rejected", OLYRV_REJECTED, qfalse, qfalse},
        {"restore", OLYRV_RESTORE, qtrue, qtrue},
    };
    int i, a = 1, o;

    memset(out, 0, sizeof(*out));
    out->op = OLYRV_BAD;
    out->pool = -1;
    if (argc < 1 || !argv[0]) {
        return qfalse;
    }
    for (o = 0; o < (int)(sizeof(ops) / sizeof(ops[0])) && strcmp(argv[0], ops[o].word); o++) {
    }
    if (o == (int)(sizeof(ops) / sizeof(ops[0]))) {
        return qfalse;
    }
    // an event name: only letters and digits, and one the tables have
    if (a < argc && argv[a] && argv[a][0]) {
        const char *p;
        int len = (int)strlen(argv[a]);
        qboolean word = len > 0 && len < (int)sizeof(out->event);

        for (p = argv[a]; word && *p; p++) {
            word = (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9');
        }
        if (word && isEvent && isEvent(argv[a])) {
            Q_strncpyz(out->event, argv[a], sizeof(out->event));
            a++;
        }
    }
    if (ops[o].needsEvent && !out->event[0]) {
        return qfalse;
    }
    if (ops[o].needsRank) {
        const char *r = a < argc ? argv[a] : NULL;
        int max = ops[o].op == OLYRV_RESTORE ? OLYRV_MAX_REJECTED : OLYRV_MAX_RANK;

        if (!r || !r[0] || strlen(r) > 2 || r[0] < '1' || r[0] > '9' || (r[1] && (r[1] < '0' || r[1] > '9'))) {
            return qfalse;
        }
        out->rank = atoi(r);
        if (out->rank < 1 || out->rank > max) {
            return qfalse;
        }
        a++;
    }
    if (a < argc && argv[a]) {
        for (i = 0; i < 3 && strcmp(argv[a], olyPoolWords[i]); i++) {
        }
        if (i == 3) {
            return qfalse;
        }
        out->pool = i;
        a++;
    }
    if (a != argc) {
        return qfalse;  // anything more is refused
    }
    out->op = ops[o].op;
    return qtrue;
}

#endif
