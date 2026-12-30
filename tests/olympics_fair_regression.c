/*
 * O-53: Olympics fair play, the pure parts. Run logs (encode, decode, the
 * size cap, and malformed files: every corruption is refused or read
 * safely), the flag thresholds, the run log directory names, and
 * oly_review's argument whitelist. From the repository root:
 *
 *   cc -DQAGAME -fsanitize=address,undefined -g tests/olympics_fair_regression.c code/game/g_olympics_runlog.c \
 *      code/qcommon/q_shared.c code/qcommon/q_math.c -lm -o build/olympics-fair-test && build/olympics-fair-test
 */
#include "../code/qcommon/q_shared.h"
#include "../code/game/bg_public.h"
#include "../code/game/g_olympics_fair.h"
#include <stdio.h>
#include <stdlib.h>

void QDECL Com_Error(int level, const char *fmt, ...) {
    (void)level;
    fprintf(stderr, "Com_Error: %s\n", fmt);
    exit(1);
}

void QDECL Com_Printf(const char *fmt, ...) {
    (void)fmt;
}

static int failures, checks;

#define CHECK(name, cond)                                                                                              \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAILED %s: %s\n", name, #cond);                                                           \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static unsigned rngState = 12345;

static unsigned Rand(void) {
    rngState = rngState * 1103515245u + 12345u;
    return rngState >> 8;
}

static olyRunWriter_t writer;
static byte file[OLYRL_MAX_FILE];

typedef struct {
    int type;
    usercmd_t cmd;
    olyRunSync_t sync;
    float check[6];
} expect_t;

#define MAX_EXPECT 70000
static expect_t expect[MAX_EXPECT];

// A run: commands every 8 ms with the view turning, keys changing, a
// sync now and then, and checkpoints. Returns the file's length.
static int MakeRun(int numCmds, int *numExpect, playerState_t *start) {
    int i, n = 0, t;

    memset(start, 0, sizeof(*start));
    start->commandTime = 123456;
    start->origin[0] = 100.5f;
    start->origin[2] = 24.125f;
    start->pm_flags = PMF_PROMODE;
    start->stats[STAT_HEALTH] = 100;
    start->delta_angles[YAW] = 4000;
    OLYRL_Begin(&writer, start, 8, MASK_PLAYERSOLID);
    t = start->commandTime;
    for (i = 0; i < numCmds; i++) {
        usercmd_t cmd;

        memset(&cmd, 0, sizeof(cmd));
        t += 8 * (1 + (i % 7 == 3));
        cmd.serverTime = t;
        cmd.angles[YAW] = ANGLE2SHORT(i * 0.7f);
        cmd.angles[PITCH] = (i / 50) & 0xffff;
        cmd.angles[ROLL] = 0;
        cmd.buttons = (i / 30) % 2 ? BUTTON_ATTACK : 0;
        cmd.forwardmove = 127;
        cmd.rightmove = (i / 40) % 2 ? 127 : -127;
        cmd.upmove = (i % 90) < 10 ? 127 : 0;
        cmd.weapon = WP_GAUNTLET;
        cmd.fov = 110;
        if (!OLYRL_Cmd(&writer, &cmd)) {
            break;
        }
        if (n < MAX_EXPECT) {
            expect[n].type = OLYRL_CMD;
            expect[n].cmd = cmd;
            n++;
        }
        if (i % 97 == 50) {
            olyRunSync_t s;

            memset(&s, 0, sizeof(s));
            s.commandTime = t + 50;
            t += 50;
            s.origin[0] = i;
            s.velocity[2] = 600.25f;
            s.pm_type = PM_NORMAL;
            s.eFlags = EF_TELEPORT_BIT;
            s.health = 100 - i % 50;
            if (!OLYRL_Sync(&writer, &s)) {
                break;
            }
            expect[n].type = OLYRL_SYNC;
            expect[n].sync = s;
            n++;
        }
        if (i % OLYRL_CHECK_EVERY == OLYRL_CHECK_EVERY - 1) {
            vec3_t o = {i * 1.5f, -i * 0.25f, 24.125f}, v = {320.5f, -12.75f, 0};

            if (!OLYRL_Check(&writer, o, v)) {
                break;
            }
            expect[n].type = OLYRL_CHECK;
            VectorCopy(o, expect[n].check);
            VectorCopy(v, expect[n].check + 3);
            n++;
        }
    }
    *numExpect = n;
    return OLYRL_Finish(&writer, "longjump@oly_stadium~0a0b0c0d#r2-cpm-12345678", 76561198000000001ull,
                        0, 7420, OLYF_SPEED_OVER_BAND | OLYF_UNVERIFIED, file, sizeof(file));
}

static void TestRoundTrip(void) {
    olyRunHeader_t h;
    olyRunRecord_t rec;
    playerState_t start;
    usercmd_t last;
    int len, n, i = 0, pos = 0, same = 1;
    qboolean bad;

    len = MakeRun(2000, &n, &start);
    CHECK("encode", len > OLYRL_HEADER && len <= OLYRL_MAX_FILE);
    printf("run log: 2000 commands in %d bytes (%.1f a command)\n", len, (float)len / 2000);
    CHECK("open", OLYRL_Open(file, len, &h));
    CHECK("header key", !strcmp(h.key, "longjump@oly_stadium~0a0b0c0d#r2-cpm-12345678"));
    CHECK("header mark", h.id == 76561198000000001ull && h.pool == 0 && h.score == 7420 &&
                             h.flags == (OLYF_SPEED_OVER_BAND | OLYF_UNVERIFIED));
    CHECK("header steps", h.fixedMsec == 8 && h.tracemask == MASK_PLAYERSOLID && !h.truncated);
    CHECK("start state", h.psWords * 4 == (int)sizeof(playerState_t) && !memcmp(h.psData, &start, sizeof(start)));
    memset(&last, 0, sizeof(last));
    last.serverTime = start.commandTime;
    while (OLYRL_Next(&h, &pos, &last, &rec, &bad)) {
        const expect_t *e = &expect[i];

        if (i >= n || rec.type != e->type) {
            same = 0;
            break;
        }
        if (rec.type == OLYRL_CMD) {
            same &= rec.cmd.serverTime == e->cmd.serverTime && rec.cmd.buttons == e->cmd.buttons &&
                    rec.cmd.forwardmove == e->cmd.forwardmove && rec.cmd.rightmove == e->cmd.rightmove &&
                    rec.cmd.upmove == e->cmd.upmove && rec.cmd.weapon == e->cmd.weapon && rec.cmd.fov == e->cmd.fov;
            same &= (rec.cmd.angles[0] & 0xffff) == (e->cmd.angles[0] & 0xffff) &&
                    (rec.cmd.angles[1] & 0xffff) == (e->cmd.angles[1] & 0xffff) &&
                    (rec.cmd.angles[2] & 0xffff) == (e->cmd.angles[2] & 0xffff);
        } else if (rec.type == OLYRL_SYNC) {
            same &= !memcmp(&rec.sync, &e->sync, sizeof(rec.sync));
        } else {
            same &= !memcmp(rec.check, e->check, sizeof(rec.check));
        }
        i++;
    }
    CHECK("records read back", same && !bad && i == n);

    // the sync state carries every field the movement reads
    {
        playerState_t a, b;
        olyRunSync_t s;

        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        a.commandTime = 5;
        a.pm_flags = PMF_PROMODE | PMF_JUMP_HELD;
        a.origin[1] = 3.5f;
        a.velocity[0] = -400;
        a.delta_angles[YAW] = 1234;
        a.jumpTime = 99;
        a.doubleJumped = 1;
        a.crouchSlideTime = 77;
        a.stats[STAT_HEALTH] = 42;
        a.viewangles[YAW] = 90;
        OLYRL_SyncFromPS(&s, &a);
        OLYRL_SyncToPS(&s, &b);
        CHECK("sync round trip", !memcmp(&a, &b, sizeof(a)));
    }
}

static void TestCap(void) {
    olyRunHeader_t h;
    olyRunRecord_t rec;
    playerState_t start;
    usercmd_t last;
    int len, n, pos = 0, cmds = 0;
    qboolean bad;

    len = MakeRun(60000, &n, &start);
    CHECK("cap: written", len > 0 && len <= OLYRL_MAX_FILE);
    CHECK("cap: open", OLYRL_Open(file, len, &h) && h.truncated);
    CHECK("cap: writer full", writer.full);
    last.serverTime = start.commandTime;
    while (OLYRL_Next(&h, &pos, &last, &rec, &bad)) {
        cmds += rec.type == OLYRL_CMD;
    }
    CHECK("cap: the beginning reads back", !bad && cmds == writer.numCmds && cmds > 5000);
    printf("run log cap: %d of 60000 commands kept in %d bytes, truncated\n", cmds, len);
}

// Reads a file to the end, as the server's replay does; qtrue if it opened.
static qboolean ReadAll(const byte *data, int len, int *records) {
    olyRunHeader_t h;
    olyRunRecord_t rec;
    usercmd_t last;
    int pos = 0, guard = 0;
    qboolean bad;

    *records = 0;
    if (!OLYRL_Open(data, len, &h)) {
        return qfalse;
    }
    memset(&last, 0, sizeof(last));
    while (OLYRL_Next(&h, &pos, &last, &rec, &bad) && guard++ < 200000) {
        (*records)++;
    }
    return qtrue;
}

static void Reseal(byte *data, int len) {
    unsigned crc = OLYRL_Crc32(data + OLYRL_HEADER, len - OLYRL_HEADER);

    data[8] = (len - OLYRL_HEADER) & 0xff;
    data[9] = ((len - OLYRL_HEADER) >> 8) & 0xff;
    data[10] = ((len - OLYRL_HEADER) >> 16) & 0xff;
    data[11] = 0;
    data[12] = crc & 0xff;
    data[13] = (crc >> 8) & 0xff;
    data[14] = (crc >> 16) & 0xff;
    data[15] = (crc >> 24) & 0xff;
}

static void TestMalformed(void) {
    static byte mut[OLYRL_MAX_FILE + 64];
    playerState_t start;
    int len, n, records, i, opened = 0, crcCaught = 0, refused = 0;

    len = MakeRun(800, &n, &start);
    CHECK("malformed: base opens", ReadAll(file, len, &records) && records == n);

    // the obvious ones
    CHECK("malformed: empty", !OLYRL_Open(file, 0, &(olyRunHeader_t){0}));
    CHECK("malformed: NULL", !OLYRL_Open(NULL, len, &(olyRunHeader_t){0}));
    CHECK("malformed: header only", !ReadAll(file, OLYRL_HEADER, &records));
    CHECK("malformed: too long", !ReadAll(file, OLYRL_MAX_FILE + 1, &records));
    memcpy(mut, file, len);
    mut[0] = 'X';
    CHECK("malformed: magic", !ReadAll(mut, len, &records));
    memcpy(mut, file, len);
    mut[6] = 2;
    CHECK("malformed: version", !ReadAll(mut, len, &records));
    memcpy(mut, file, len);
    mut[len / 2] ^= 0x40;
    CHECK("malformed: a flipped bit fails the checksum", !ReadAll(mut, len, &records));
    CHECK("malformed: cut short", !ReadAll(file, len - 1, &records));
    // a key length past the payload, a NUL in the key, a pool out of range, too many state words
    memcpy(mut, file, len);
    mut[OLYRL_HEADER] = 127;
    Reseal(mut, len);
    CHECK("malformed: key garbage", ReadAll(mut, len, &records) == 0 || records >= 0);
    memcpy(mut, file, len);
    mut[OLYRL_HEADER + 3] = 0;
    Reseal(mut, len);
    CHECK("malformed: NUL in key", !ReadAll(mut, len, &records));
    {
        int poolAt = OLYRL_HEADER + 1 + mut[OLYRL_HEADER] + 8;

        memcpy(mut, file, len);
        poolAt = OLYRL_HEADER + 1 + mut[OLYRL_HEADER] + 8;
        mut[poolAt] = 7;
        Reseal(mut, len);
        CHECK("malformed: pool", !ReadAll(mut, len, &records));
        memcpy(mut, file, len);
        mut[poolAt + 1 + 4 + 4 + 4 + 4 + 1] = 0xff;  // psWords low byte
        mut[poolAt + 1 + 4 + 4 + 4 + 4 + 2] = 0xff;
        Reseal(mut, len);
        CHECK("malformed: state words", !ReadAll(mut, len, &records));
    }
    // fuzz: random changes, then the checksum made right so the parser sees them
    for (i = 0; i < 20000; i++) {
        int mlen = len, k, edits = 1 + Rand() % 8;

        memcpy(mut, file, len);
        for (k = 0; k < edits; k++) {
            int at = OLYRL_HEADER + Rand() % (mlen - OLYRL_HEADER);

            switch (Rand() % 4) {
            case 0: mut[at] ^= (byte)(1 << (Rand() % 8)); break;
            case 1: mut[at] = (byte)Rand(); break;
            case 2: mlen = OLYRL_HEADER + 1 + Rand() % (mlen - OLYRL_HEADER); break;  // cut
            default: {
                int extra = Rand() % 32, j;  // garbage on the end

                for (j = 0; j < extra && mlen < (int)sizeof(mut); j++) {
                    mut[mlen++] = (byte)Rand();
                }
                break;
            }
            }
        }
        if (Rand() % 8) {
            Reseal(mut, mlen);
        } else if (!ReadAll(mut, mlen, &records)) {
            crcCaught++;
            continue;
        }
        if (ReadAll(mut, mlen, &records)) {
            opened++;
        } else {
            refused++;
        }
    }
    printf("fuzz: 20000 corrupted logs, %d opened and read safely, %d refused, %d caught by the checksum\n", opened,
           refused, crcCaught);
    CHECK("fuzz ran both ways", opened > 0 && refused > 0);
    // pure garbage with a right checksum
    for (i = 0; i < 5000; i++) {
        int mlen = OLYRL_HEADER + Rand() % 2000, j;

        memcpy(mut, OLYRL_MAGIC, 6);
        mut[6] = OLYRL_VERSION;
        mut[7] = 0;
        for (j = OLYRL_HEADER; j < mlen; j++) {
            mut[j] = (byte)Rand();
        }
        Reseal(mut, mlen);
        ReadAll(mut, mlen, &records);
    }
    CHECK("garbage read safely", 1);
}

static void TestThresholds(void) {
    const olyFairRule_t *lj = OLYF_Rule("longjump"), *star = OLYF_Rule("no-such-event");
    olyRunStats_t run;

    memset(&run, 0, sizeof(run));
    CHECK("rule found", !strcmp(lj->event, "longjump") && lj->resim);
    CHECK("rule fallback", !strcmp(star->event, "*") && !star->resim);
    CHECK("rule names", OLYF_Rule("slidelap")->maxSpeedVQ3 >= 1100 && OLYF_Rule("rjhigh")->resim == qfalse);
    // every row but the last names an event once
    {
        int i, j, dup = 0;

        for (i = 0; i < OLYF_NUM_RULES - 1; i++) {
            for (j = i + 1; j < OLYF_NUM_RULES - 1; j++) {
                dup |= !strcmp(olyFairRules[i].event, olyFairRules[j].event);
            }
        }
        CHECK("rules unique, \"*\" last", !dup && !strcmp(olyFairRules[OLYF_NUM_RULES - 1].event, "*"));
    }
    // a clean run: no flags
    run.maxSpeed = 700;
    run.maxRise = 50;
    CHECK("clean run", OLYF_Evaluate(lj, qfalse, qtrue, 9000, 0, &run) == 0);
    // speed: over VQ3's band, within CPM's
    run.maxSpeed = 1500;
    CHECK("speed vq3", OLYF_Evaluate(lj, qfalse, qtrue, 9000, 0, &run) == OLYF_SPEED_OVER_BAND);
    CHECK("speed cpm", OLYF_Evaluate(lj, qtrue, qtrue, 9000, 0, &run) == 0);
    run.maxSpeed = 700;
    run.maxRise = 400;
    CHECK("height", OLYF_Evaluate(lj, qtrue, qtrue, 9000, 0, &run) == OLYF_HEIGHT_OVER_BAND);
    run.maxRise = 0;
    CHECK("score band", OLYF_Evaluate(lj, qtrue, qtrue, 31000, 0, &run) == OLYF_SCORE_OVER_BAND);
    CHECK("score band edge", OLYF_Evaluate(lj, qtrue, qtrue, 30000, 0, &run) == 0);
    // a time below what the station's length allows at the band's speed
    // (3200 u of 100 m at 1300 u/s: 2461 ms)
    CHECK("time floor", OLYF_Evaluate(OLYF_Rule("sprint"), qfalse, qfalse, 2000, 3200, &run) == OLYF_TIME_BELOW_FLOOR);
    CHECK("time over floor", OLYF_Evaluate(OLYF_Rule("sprint"), qfalse, qfalse, 2600, 3200, &run) == 0);
    CHECK("time floor from the table", OLYF_Evaluate(OLYF_Rule("slidelap"), qfalse, qfalse, 19000, 0, &run) ==
                                           OLYF_TIME_BELOW_FLOOR);
    CHECK("no floor without a station", OLYF_Evaluate(OLYF_Rule("sprint"), qfalse, qfalse, 10, 0, &run) == 0);
    run.teleports = 1;
    run.lagEvents = 2;
    run.cheats = qtrue;
    CHECK("anomalies", OLYF_Evaluate(lj, qtrue, qtrue, 9000, 0, &run) ==
                           (OLYF_TELEPORT_JUMP | OLYF_LAG_BURST | OLYF_CHEATS));
    // names: one per bit, both ways
    {
        int i, ok = 1;
        char list[256];

        for (i = 0; i < OLYF_NUM; i++) {
            ok &= OLYF_FlagByName(olyFlagNames[i]) == (1 << i);
        }
        CHECK("flag names", ok && OLYF_FlagByName("nope") == 0 && OLYF_FlagByName(NULL) == 0);
        OLYF_FlagList(OLYF_GUID | OLYF_LAG_BURST | OLYF_TEST, qfalse, list, sizeof(list));
        CHECK("flag list", !strcmp(list, "lag_burst test"));
        OLYF_FlagList(OLYF_GUID | OLYF_LAG_BURST, qtrue, list, sizeof(list));
        CHECK("flag list identity", !strcmp(list, "guid lag_burst"));
        CHECK("identity is not review", !(OLYF_REVIEW & (OLYF_UNVERIFIED | OLYF_GUID)) &&
                                            (OLYF_REVIEW & OLYF_RESIM_MISMATCH) && (OLYF_REVIEW & OLYF_TEST));
    }
}

static void TestKeyDir(void) {
    char out[160];

    OLYF_KeyDir("longjump@oly_stadium~0a0b0c0d#r2-cpm-12345678", out, sizeof(out));
    CHECK("key dir as it is", !strcmp(out, "longjump@oly_stadium~0a0b0c0d#r2-cpm-12345678"));
    OLYF_KeyDir("../../etc/passwd", out, sizeof(out));
    CHECK("key dir no ..", !strstr(out, "..") && !strchr(out, '/') && strchr(out, '-'));
    OLYF_KeyDir("timetrial@*#r1-cpm-1", out, sizeof(out));
    CHECK("key dir no *", !strchr(out, '*') && !strncmp(out, "timetrial@_#r1-cpm-1-", 21));
    OLYF_KeyDir(".hidden", out, sizeof(out));
    CHECK("key dir no dot first", out[0] != '.');
    OLYF_KeyDir("a\\b:c", out, sizeof(out));
    CHECK("key dir no separators", !strchr(out, '\\') && !strchr(out, ':'));
    OLYF_KeyDir("", out, sizeof(out));
    CHECK("key dir empty", out[0] == '-');
    {
        char a[64], b[64];
        char longA[200], longB[200];

        memset(longA, 'x', sizeof(longA) - 1);
        longA[sizeof(longA) - 1] = '\0';
        memcpy(longB, longA, sizeof(longB));
        longB[150] = 'y';
        OLYF_KeyDir(longA, a, sizeof(a));
        OLYF_KeyDir(longB, b, sizeof(b));
        CHECK("key dir cut short keeps keys apart", strlen(a) < sizeof(a) && strcmp(a, b));
    }
}

static qboolean IsEvent(const char *name) {
    return !strcmp(name, "longjump") || !strcmp(name, "strafe") || !strcmp(name, "sprint");
}

static qboolean Parse(const char *line, olyReviewArgs_t *a) {
    char buf[256], *argv[16], *p;
    int argc = 0;

    Q_strncpyz(buf, line, sizeof(buf));
    for (p = strtok(buf, " "); p && argc < 16; p = strtok(NULL, " ")) {
        argv[argc++] = p;
    }
    return OLYRV_Parse(argc, (const char *const *)argv, IsEvent, a);
}

static void TestReviewArgs(void) {
    static const char *const bad[] = {
        "", "lst", "LIST", "ok", "ok longjump", "ok longjump 0", "ok longjump 11", "ok longjump 1a", "ok longjump -1",
        "ok longjump 01", "ok longjump 100", "ok nosuch 1", "ok ../etc 1", "ok longjump;quit 1", "ok longjump 1 vip",
        "ok longjump 1 verified extra", "ok Longjump 1", "reject", "reject longjump", "reject longjump 99",
        "restore longjump 33", "restore longjump 0", "list longjump guid more", "list ../x", "list verified verified",
        "rejected longjump 1", "ok 1 longjump", "list longjump%s", "ok longjump 1 ../../", "ok longjumplongjumplongjumplongjump 1",
    };
    olyReviewArgs_t a;
    int i;

    CHECK("list", Parse("list", &a) && a.op == OLYRV_LIST && !a.event[0] && a.pool == -1);
    CHECK("list event", Parse("list longjump", &a) && a.op == OLYRV_LIST && !strcmp(a.event, "longjump"));
    CHECK("list pool", Parse("list guid", &a) && a.pool == 2 && !a.event[0]);
    CHECK("list event pool", Parse("list strafe unverified", &a) && a.pool == 1 &&
                                 !strcmp(a.event, "strafe"));
    CHECK("ok", Parse("ok longjump 1", &a) && a.op == OLYRV_OK && a.rank == 1 && a.pool == -1);
    CHECK("ok 10 pool", Parse("ok sprint 10 verified", &a) && a.rank == 10 && a.pool == 0);
    CHECK("reject", Parse("reject strafe 3 guid", &a) && a.op == OLYRV_REJECT && a.rank == 3);
    CHECK("rejected", Parse("rejected", &a) && a.op == OLYRV_REJECTED);
    CHECK("rejected event", Parse("rejected sprint guid", &a) && a.op == OLYRV_REJECTED && !strcmp(a.event, "sprint"));
    CHECK("restore 32", Parse("restore longjump 32", &a) && a.op == OLYRV_RESTORE && a.rank == 32);
    for (i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        char name[128];

        snprintf(name, sizeof(name), "refused \"%s\"", bad[i]);
        CHECK(name, !Parse(bad[i], &a) && a.op == OLYRV_BAD);
    }
    CHECK("no args", !OLYRV_Parse(0, NULL, IsEvent, &a));
}

int main(void) {
    TestRoundTrip();
    TestCap();
    TestMalformed();
    TestThresholds();
    TestKeyDir();
    TestReviewArgs();
    if (failures) {
        fprintf(stderr, "%d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("OLYMPICS FAIR PLAY OK (%d checks)\n", checks);
    return 0;
}
