/*
 * Olympics records and stations: player files, personal bests, server boards
 * and the per-map station files.
 * Links the release game objects with stubbed engine calls that read and
 * write real files under a temporary directory. From the repository root:
 *
 * b=build/release-darwin-arm64/baseq3   (or build/release-linux-x86_64/baseq3)
 * cc -DQAGAME tests/olympics_records_regression.c "$b"/game/g_olympics_{records,json,stations}.o \
 *    "$b"/game/g_json.o "$b"/qcommon/q_{math,shared}.o -lm -o build/olympics-records-test && build/olympics-records-test
 */
#include "../code/game/g_local.h"
#include "../code/game/g_olympics_marks.h"
#include "../code/game/g_olympics_physics.h"
#include "../code/game/g_olympics_fair.h"
#include "../code/cgame/cg_olympics.h"
#undef NDEBUG  /* the checks below do real work */
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

gentity_t g_entities[MAX_GENTITIES];

static char root[512];
static FILE *files[64];
static char lastPrint[4096];

void QDECL Com_Error(int level, const char *error, ...) {
    (void)level;
    fprintf(stderr, "Com_Error: %s\n", error);
    abort();
}

void QDECL Com_Printf(const char *msg, ...) {
    (void)msg;
}

void QDECL G_Printf(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

void trap_SendServerCommand(int clientNum, const char *text) {
    (void)clientNum;
    Q_strcat(lastPrint, sizeof(lastPrint), text);
}

// the clock moves one second per call, so every mark has its own time
int trap_RealTime(qtime_t *qtime) {
    static int seconds;

    memset(qtime, 0, sizeof(*qtime));
    qtime->tm_year = 126;
    qtime->tm_mon = 11;
    qtime->tm_mday = 26;
    qtime->tm_hour = 16 + seconds / 3600;
    qtime->tm_min = (seconds / 60) % 60;
    qtime->tm_sec = seconds % 60;
    seconds++;
    return 0;
}

static void MakeDirs(const char *path) {
    char tmp[1024];
    char *p;

    Q_strncpyz(tmp, path, sizeof(tmp));
    for (p = tmp + strlen(root) + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
}

int trap_FS_FOpenFile(const char *qpath, fileHandle_t *f, fsMode_t mode) {
    char path[1024];
    FILE *fp;
    int h;
    long len;

    snprintf(path, sizeof(path), "%s/%s", root, qpath);
    if (mode == FS_WRITE) {
        MakeDirs(path);
    }
    fp = fopen(path, mode == FS_WRITE ? "wb" : "rb");
    if (!fp) {
        *f = 0;
        return -1;
    }
    for (h = 1; h < 64 && files[h]; h++) {
    }
    assert(h < 64);
    files[h] = fp;
    *f = h;
    if (mode != FS_READ) {
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    return (int)len;
}

void trap_FS_Read(void *buffer, int len, fileHandle_t f) {
    fread(buffer, 1, len, files[f]);
}

void trap_FS_Write(const void *buffer, int len, fileHandle_t f) {
    fwrite(buffer, 1, len, files[f]);
}

void trap_FS_FCloseFile(fileHandle_t f) {
    fclose(files[f]);
    files[f] = NULL;
}

int trap_FS_GetFileList(const char *path, const char *extension, char *listbuf, int bufsize) {
    char dirPath[1024];
    DIR *d;
    struct dirent *de;
    int count = 0, used = 0;

    snprintf(dirPath, sizeof(dirPath), "%s/%s", root, path);
    d = opendir(dirPath);
    if (!d) {
        return 0;
    }
    while ((de = readdir(d)) != NULL) {
        int n = (int)strlen(de->d_name);
        int e = (int)strlen(extension);

        if (n <= e || strcmp(de->d_name + n - e, extension) || used + n + 1 > bufsize) {
            continue;
        }
        memcpy(listbuf + used, de->d_name, n + 1);
        used += n + 1;
        count++;
    }
    closedir(d);
    return count;
}

void trap_Cvar_VariableStringBuffer(const char *name, char *buffer, int size) {
    Q_strncpyz(buffer, !strcmp(name, "mapname") ? "OlyTest" : "", size);
}

// "laptime" is the one lower-is-better event in these tests
qboolean OLY_EventHigherIsBetter(const char *eventName) {
    return Q_stricmp(eventName, "laptime") != 0;
}

const char *OLY_FormatScore(const char *eventName, int score) {
    (void)eventName;
    return va("%d", score);
}

static const char *LJ = "longjump@*#r1-deadbeef";
static const char *LAP = "laptime@campgrounds#r1-deadbeef";

static void ExpectBoard(olyPool_t pool, const char *key, int count, const uint64_t *ids, const int *scores) {
    const olyRecord_t *recs;
    int n = OLYR_Board(pool, key, &recs), i;

    if (n != count) {
        fprintf(stderr, "board %s: %d rows, expected %d\n", key, n, count);
        assert(0);
    }
    for (i = 0; i < count; i++) {
        if (recs[i].steamId != ids[i] || recs[i].score != scores[i]) {
            fprintf(stderr, "board %s row %d: %llu %d, expected %llu %d\n", key, i,
                    (unsigned long long)recs[i].steamId, recs[i].score, (unsigned long long)ids[i], scores[i]);
            assert(0);
        }
    }
}

static int ReadFile(const char *qpath, char *out, int size) {
    char path[1024];
    FILE *fp;
    int n;

    snprintf(path, sizeof(path), "%s/%s", root, qpath);
    fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }
    n = (int)fread(out, 1, size - 1, fp);
    out[n] = '\0';
    fclose(fp);
    return n;
}

// a named check: the failure says which one
#define CHECK(name, cond)                                         \
    do {                                                          \
        if (!(cond)) {                                            \
            fprintf(stderr, "FAILED %s: %s\n", name, #cond);     \
            abort();                                              \
        }                                                         \
    } while (0)

static void ExpectDelta(int score, int pb, int decimals, const char *want) {
    char got[32];

    OLY_FormatDelta(score, pb, decimals, got, sizeof(got));
    if (strcmp(got, want)) {
        fprintf(stderr, "FAILED pb delta: %d vs %d (%d decimals) gave \"%s\", expected \"%s\"\n", score, pb,
                decimals, got, want);
        abort();
    }
}

// O-26: the physics presets and the keys of marks from before O-26.
static void TestPhysics(void) {
    char out[OLY_KEY_LEN];
    int p, i;

    // both presets set the same cvars, in the same order: switching from one
    // to the other leaves nothing of the first behind
    CHECK("two presets", OLY_NUM_PHYSICS == 2);
    for (p = 1; p < OLY_NUM_PHYSICS; p++) {
        CHECK("same cvar count", olyPhysicsList[p].numCvars == olyPhysicsList[0].numCvars);
        for (i = 0; i < olyPhysicsList[0].numCvars; i++) {
            CHECK("same cvars", !strcmp(olyPhysicsList[p].cvars[i].name, olyPhysicsList[0].cvars[i].name));
            CHECK("a value for each", olyPhysicsList[p].cvars[i].value[0] != '\0');
        }
    }
    CHECK("find by name", OLY_FindPhysics("vq3") == &olyPhysicsList[0] && OLY_FindPhysics("CPM") == &olyPhysicsList[1]);
    CHECK("unknown physics", !OLY_FindPhysics("pql") && !OLY_FindPhysics("") && !OLY_FindPhysics(NULL));
    CHECK("default physics", OLY_FindPhysics(OLY_PHYSICS_DEFAULT) != NULL);
    // VQ3 is VQL (no PMF_PROMODE) with its additions off; CPM is PQL
    CHECK("vq3 no air control", atof(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "pmove_AirControl")) == 0);
    CHECK("cpm air control", atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_AirControl")) != 0);
    CHECK("vq3 no chain jump bonus", atof(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "pmove_JumpVelocityScaleAdd")) == 0);
    CHECK("vq3 no ramp jump", atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "pmove_RampJump")) == 0);
    CHECK("cpm double jump",
          atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_ChainJumpVelocity")) == 100 &&
              atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_JumpVelocityTimeThreshold")) *
                      atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_JumpVelocityTimeThresholdOffset")) == 400);
    CHECK("jump 270", atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "pmove_JumpVelocity")) == 270 &&
                          atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_JumpVelocity")) == 270);
    CHECK("vq3 rocket", atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_velocity_rl")) == 900 &&
                            atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_splashdamage_rl")) == 100);
    CHECK("not in a preset", OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_noPlayerClip") == NULL);

    // O-35: every cvar a preset sets is in the record rules (but the pushes
    // on others, which no event uses), so a mark is keyed by all of them
    for (p = 0; p < OLY_NUM_PHYSICS; p++) {
        for (i = 0; i < olyPhysicsList[p].numCvars; i++) {
            const char *name = olyPhysicsList[p].cvars[i].name;
            int r;

            for (r = 0; r < OLY_NUM_RULES && Q_stricmp(name, olyRuleCvars[r]); r++) {
            }
            if (r == OLY_NUM_RULES) {
                // O-44b: or a round rule, which the presets pin to 0
                int k;

                for (k = 0; k < OLY_NUM_ROUND_RULES && Q_stricmp(name, olyRoundRuleCvars[k]); k++) {
                }
                if (k < OLY_NUM_ROUND_RULES && !strcmp(olyPhysicsList[p].cvars[i].value, "0")) {
                    continue;
                }
            }
            if (r == OLY_NUM_RULES && strcmp(name, "g_knockback_rl") && strcmp(name, "g_knockback_z")) {
                fprintf(stderr, "FAILED preset %s sets %s, which is not in the record rules\n",
                        olyPhysicsList[p].name, name);
                abort();
            }
        }
    }
    // and the plasma gun's and the grenade's are in both presets
    for (i = OLY_RULES_O26; i < OLY_NUM_RULES; i++) {  // and O-53's fixed steps
        if (!OLY_PhysicsValue(OLY_FindPhysics("vq3"), olyRuleCvars[i]) ||
            !OLY_PhysicsValue(OLY_FindPhysics("cpm"), olyRuleCvars[i])) {
            fprintf(stderr, "FAILED %s is not in both presets\n", olyRuleCvars[i]);
            abort();
        }
    }
    CHECK("rules before O-35", OLY_RULES_LEGACY == 46 && !strcmp(olyRuleCvars[OLY_RULES_LEGACY - 1], "oly_strafeTime") &&
                                   OLY_RULES_O26 == 47 && !strcmp(olyRuleCvars[OLY_RULES_O26 - 1], "g_splashdamage_rl"));
    // O-53: fixed 8 ms steps in both presets, and in the rules after the weapons
    CHECK("fixed steps", OLY_NUM_RULES == 60 && OLY_RULES_O35 == 58 && !strcmp(olyRuleCvars[58], "pmove_fixed") &&
                             !strcmp(olyRuleCvars[59], "pmove_msec") &&
                             !strcmp(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "pmove_fixed"), "1") &&
                             !strcmp(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "pmove_msec"), "8") &&
                             !OLY_WeaponRule("pmove_fixed"));
    CHECK("weapon rules", OLY_RULES_O35 == 58 && OLY_WeaponRule("g_knockback_pg_self") && OLY_WeaponRule("weapon_reload_gl") &&
                              !OLY_WeaponRule("g_splashdamage_rl") && !OLY_WeaponRule("pmove_AirControl") &&
                              !OLY_WeaponRule(NULL));
    // VQ3: Quake 3's plasma gun and grenade launcher; CPM: Quake Live's race factory
    CHECK("vq3 plasma", atof(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_knockback_pg_self")) == 1 &&
                            atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_splashradius_pg")) == 20 &&
                            atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_splashdamage_pg")) == 15);
    CHECK("vq3 grenade", atof(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_knockback_gl")) == 1 &&
                             atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "g_velocity_gl")) == 700);
    CHECK("cpm plasma", atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "g_knockback_pg_self")) == 1.3 &&
                            atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "g_knockback_pg")) == 1.25 &&
                            atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "g_splashradius_pg")) == 32);
    CHECK("cpm grenade", atof(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "g_knockback_gl")) == 1.1 &&
                             atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "g_velocity_gl")) == 800);
    CHECK("same reloads", atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "weapon_reload_pg")) == 100 &&
                              atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "weapon_reload_pg")) == 100 &&
                              atoi(OLY_PhysicsValue(OLY_FindPhysics("vq3"), "weapon_reload_gl")) == 800 &&
                              atoi(OLY_PhysicsValue(OLY_FindPhysics("cpm"), "weapon_reload_gl")) == 800);
    // a key of the O-26 rules ("<physics>-<hash>") moves to the new rules
    CHECK("migrate O-26 rules", OLY_MigrateKey("longjump@*#r3-cpm-1a2b3c4d", "cpm-1a2b3c4d", "cpm-99999999", out,
                                               sizeof(out)) &&
                                    !strcmp(out, "longjump@*#r3-cpm-99999999"));
    CHECK("O-26 rules of the other physics", !OLY_MigrateKey("longjump@*#r3-vq3-1a2b3c4d", "cpm-1a2b3c4d",
                                                             "cpm-99999999", out, sizeof(out)));
    CHECK("legacy hash leaves O-26 keys", !OLY_MigrateKey("longjump@*#r3-cpm-1a2b3c4d", "1a2b3c4d", "cpm-99999999",
                                                          out, sizeof(out)));

    // O-35: the loadout's health, capped at the player's max health (handicap)
    CHECK("loadout health", OLY_LoadoutHealth(100, 100) == 100 && OLY_LoadoutHealth(0, 100) == 100);
    CHECK("handicap caps the loadout health", OLY_LoadoutHealth(100, 50) == 50 && OLY_LoadoutHealth(0, 50) == 50);
    CHECK("loadout health under the max", OLY_LoadoutHealth(80, 100) == 80 && OLY_LoadoutHealth(80, 125) == 80);
    CHECK("no max health, no cap", OLY_LoadoutHealth(100, 0) == 100);

    // O-37: armour over max health ticks down, but not the loadout's during an attempt
    CHECK("loadout armour holds in an attempt", !OLY_ArmorDecays(qtrue, 200, 200) && !OLY_ArmorDecays(qtrue, 150, 200));
    CHECK("armour decays outside an attempt", OLY_ArmorDecays(qfalse, 200, 200) && OLY_ArmorDecays(qfalse, 150, 0));
    CHECK("armour over the loadout decays", OLY_ArmorDecays(qtrue, 201, 200) && OLY_ArmorDecays(qtrue, 150, 0));

    // marks from before O-26: the factory's AirControl says which physics
    CHECK("legacy pql", OLY_LegacyPhysics("1") == OLY_FindPhysics("cpm"));
    CHECK("legacy vql", OLY_LegacyPhysics("0") == OLY_FindPhysics("vq3") && OLY_LegacyPhysics("") == OLY_FindPhysics("vq3"));

    // their keys get the physics in front of the new hash
    CHECK("migrate any map", OLY_MigrateKey("longjump@*#r3-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)) &&
                                 !strcmp(out, "longjump@*#r3-cpm-99999999"));
    CHECK("migrate station",
          OLY_MigrateKey("longjump@oly_stadium~abcd1234#r12-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)) &&
              !strcmp(out, "longjump@oly_stadium~abcd1234#r12-cpm-99999999"));
    CHECK("migrate race course", OLY_MigrateKey("timetrial@oly_stadium~race#r1-1a2b3c4d", "1a2b3c4d", "vq3-0", out,
                                                sizeof(out)) &&
                                     !strcmp(out, "timetrial@oly_stadium~race#r1-vq3-0"));
    CHECK("already migrated", !OLY_MigrateKey("longjump@*#r3-cpm-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)));
    CHECK("other rules", !OLY_MigrateKey("longjump@*#r3-1a2b3c4e", "1a2b3c4d", "cpm-99999999", out, sizeof(out)));
    CHECK("no version", !OLY_MigrateKey("longjump@*#r-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)) &&
                            !OLY_MigrateKey("longjump@*-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)) &&
                            !OLY_MigrateKey("1-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, sizeof(out)));
    CHECK("no migration set", !OLY_MigrateKey("longjump@*#r3-1a2b3c4d", "", "cpm-99999999", out, sizeof(out)) &&
                                  !OLY_MigrateKey("longjump@*#r3-1a2b3c4d", "1a2b3c4d", NULL, out, sizeof(out)));
    CHECK("out too small", !OLY_MigrateKey("longjump@*#r3-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, 26) &&
                               OLY_MigrateKey("longjump@*#r3-1a2b3c4d", "1a2b3c4d", "cpm-99999999", out, 27));
}

// Bots (O-13): when the pilot jumps, and who gets the medals.
static void TestBotRules(void) {
    int medal[8];
    qboolean bot[8];

    // jump on the last frame that still lands on the runway: two frames of margin
    CHECK("bot jump far from the line", !OLY_BotJumpNow(-200, 320, 0.025f));
    CHECK("bot jump in reach", OLY_BotJumpNow(-15, 320, 0.025f));
    CHECK("bot jump two frames out", OLY_BotJumpNow(-16, 320, 0.025f));
    CHECK("bot jump three frames out", !OLY_BotJumpNow(-24.5f, 320, 0.025f));
    CHECK("bot jump past the line", !OLY_BotJumpNow(0, 320, 0.025f) && !OLY_BotJumpNow(3, 320, 0.025f));
    CHECK("bot jump standing", !OLY_BotJumpNow(-1, 0, 0.025f));
    CHECK("bot jump slow frames", OLY_BotJumpNow(-60, 320, 0.1f) && !OLY_BotJumpNow(-60, 320, 0.05f));

    // medals go to people only, and only people count for the minimum
    Com_Memset(bot, 0, sizeof(bot));
    bot[0] = qtrue;
    CHECK("medals skip a bot", OLY_AssignMedals(bot, 4, qtrue, 2, medal) && medal[0] == OLY_MEDAL_NONE &&
                                   medal[1] == OLY_MEDAL_GOLD && medal[2] == OLY_MEDAL_SILVER &&
                                   medal[3] == OLY_MEDAL_BRONZE);
    bot[2] = qtrue;
    CHECK("medals around bots", OLY_AssignMedals(bot, 4, qtrue, 2, medal) && medal[0] == OLY_MEDAL_NONE &&
                                    medal[1] == OLY_MEDAL_GOLD && medal[2] == OLY_MEDAL_NONE &&
                                    medal[3] == OLY_MEDAL_SILVER);
    bot[3] = qtrue;
    CHECK("bots do not make the minimum", !OLY_AssignMedals(bot, 4, qtrue, 2, medal) && medal[0] == OLY_MEDAL_NONE &&
                                              medal[1] == OLY_MEDAL_NONE && medal[2] == OLY_MEDAL_NONE &&
                                              medal[3] == OLY_MEDAL_NONE);
    Com_Memset(bot, 0, sizeof(bot));
    CHECK("people only", OLY_AssignMedals(bot, 5, qtrue, 2, medal) && medal[2] == OLY_MEDAL_BRONZE &&
                             medal[3] == OLY_MEDAL_NONE && medal[4] == OLY_MEDAL_NONE);
    CHECK("cut short: none", !OLY_AssignMedals(bot, 5, qfalse, 2, medal) && medal[0] == OLY_MEDAL_NONE);
}

// A jump taken off `dist` units before a hurdle's centre, at `speed`, clears
// it: the player's box (half width 15) is over the hurdle (half depth 3) only
// while the feet are above its height. A model of bg_pmove's flight.
static qboolean HurdleCleared(float dist, float speed, float jumpVel, float gravity) {
    float t0 = (dist - 18.0f) / speed, t1 = (dist + 18.0f) / speed;

    if (t0 < 0) {
        return qfalse;  // already against it at take-off
    }
    return jumpVel * t0 - 0.5f * gravity * t0 * t0 >= 32.0f && jumpVel * t1 - 0.5f * gravity * t1 * t1 >= 32.0f;
}

// O-22: the hurdles, the long jump without a station, and take-off error by
// skill. The pilot only gives the inputs; these are its timing rules.
static void TestBotPilots(void) {
    float speed, frame, err, r;
    int i;

    // take-off error: largest at skill 1, a fifth of it at skill 5, clamped
    // outside 1..5, signed like r, none with r 0 or no maximum (oly_botError 0)
    CHECK("error skill 1", fabsf(OLY_BotSkillError(1, 64, 1) - 64) < 0.01f);
    CHECK("error skill 5", fabsf(OLY_BotSkillError(5, 64, 1) - 12.8f) < 0.01f);
    CHECK("error skill 3", fabsf(OLY_BotSkillError(3, 64, 0.5f) - 19.2f) < 0.01f);
    CHECK("error clamped", OLY_BotSkillError(0, 64, 1) == OLY_BotSkillError(1, 64, 1) &&
                               OLY_BotSkillError(9, 64, 1) == OLY_BotSkillError(5, 64, 1));
    CHECK("error signed", fabsf(OLY_BotSkillError(1, 32, -1) + 32) < 0.01f);
    CHECK("error none", OLY_BotSkillError(1, 64, 0) == 0 && OLY_BotSkillError(1, 0, 1) == 0);

    // O-44, slick: the strafe angle gains speed up to the cap and holds it
    // there (PM_Accelerate's step with accelerate 1), and the brake move
    // stops a slide without sending it back
    for (frame = 0.025f; frame <= 0.05f; frame += 0.025f) {
        float vx = 320, vy = 0, top = 0, t;
        int brake, n = 0;

        for (t = 0; t < 30; t += frame) {
            float sp = sqrtf(vx * vx + vy * vy), a = DEG2RAD(OLY_SlickStrafeAngle(sp, 320, 900)) * (n++ & 1 ? 1 : -1);
            float va = atan2f(vy, vx), wx = cosf(va + a), wy = sinf(va + a);
            float add = 320 - (vx * wx + vy * wy), step = 320 * frame;

            if (add > 0) {
                vx += (step < add ? step : add) * wx;
                vy += (step < add ? step : add) * wy;
            }
            if (t < 6) {
                top = sqrtf(vx * vx + vy * vy);
            }
            CHECK("slick: speed held under the cap", sqrtf(vx * vx + vy * vy) < 960);
        }
        CHECK("slick: the bot reaches the cap in 6 s", top >= 890);
        for (brake = 0; brake < 400 && sqrtf(vx * vx + vy * vy) >= 5.0f  /* OLY_STILL_SPEED */; brake++) {
            float sp = sqrtf(vx * vx + vy * vy), take = 320 * frame * OLY_SlickBrakeMove(sp, frame, 320) / 127.0f;

            CHECK("slick: a brake move never overshoots", take <= sp + 0.01f);
            vx -= vx / sp * take;
            vy -= vy / sp * take;
        }
        CHECK("slick: the brake stops the slide", brake < 400);
    }
    CHECK("slick: no strafe below the wish speed", OLY_SlickStrafeAngle(250, 320, 900) == 0);
    CHECK("slick: turn only at the cap", OLY_SlickStrafeAngle(900, 320, 900) == 90);
    CHECK("slick: no brake when still", OLY_SlickBrakeMove(0, 0.05f, 320) == 0);

    // long jump with a station: an early take-off error never makes a foul,
    // and the bot takes off no further back than the error and three frames
    for (frame = 0.025f; frame <= 0.1f; frame += 0.025f) {
        for (err = 0; err <= 64; err += 8) {
            for (i = 0; i < 8; i++) {
                float d = -500.0f - i * 320 * frame / 8;  // every phase of the frames against the line

                while (!OLY_BotJumpNow(d + err, 320, frame)) {
                    d += 320 * frame;
                    CHECK("long jump: the bot jumps", d < 0);
                }
                CHECK("long jump: take-off before the line", d < 0);
                CHECK("long jump: take-off near the line", d >= -err - 3 * 320 * frame);
            }
        }
    }

    // hurdles: from every phase of the frames, at every running speed, with
    // the base jump velocity or a chain jump's, and with the take-off error of
    // a skill 1 bot either way, every hurdle is cleared
    CHECK("hurdle: none ahead", !OLY_BotHurdleJumpNow(-1, 320, 0.05f, 275, 800));
    CHECK("hurdle: far ahead", !OLY_BotHurdleJumpNow(400, 320, 0.05f, 275, 800));
    CHECK("hurdle: in reach", OLY_BotHurdleJumpNow(100, 320, 0.05f, 275, 800));
    CHECK("hurdle: stuck against it", OLY_BotHurdleJumpNow(18, 0, 0.05f, 275, 800));
    for (speed = 250; speed <= 330; speed += 10) {
        for (frame = 0.025f; frame <= 0.05f; frame += 0.025f) {
            for (r = -1; r <= 1; r += 0.25f) {
                for (i = 0; i < 8; i++) {
                    float d = 400.0f + i * speed * frame / 8, jv;

                    err = OLY_BotSkillError(1, OLY_BOT_HURDLE_ERROR, r);
                    while (!OLY_BotHurdleJumpNow(d + err, speed, frame, 275, 800)) {
                        d -= speed * frame;
                        CHECK("hurdle: the bot jumps", d > 0);
                    }
                    for (jv = 275; jv <= 400; jv += 25) {
                        if (!HurdleCleared(d, speed, jv, 800)) {
                            fprintf(stderr, "FAILED hurdle: take-off %.1f u before it at %.0f u/s, jump %.0f, "
                                            "error %.1f, frame %.3f\n", d, speed, jv, err, frame);
                            abort();
                        }
                    }
                }
            }
        }
    }

    // long jump without a station: the run-up from arming counts every unit,
    // the take-off frame's move too, and is a foul past oly_runUp. The bot
    // speeds up from standing (ground acceleration 10) and jumps in time.
    for (frame = 0.025f; frame <= 0.1f; frame += 0.025f) {
        for (err = 0; err <= 64; err += 16) {
            float run = 0, v = 0;

            for (;;) {
                if (OLY_BotRunUpJumpNow(run + err, 256, v, frame)) {
                    break;
                }
                v = v + 10 * 320 * frame > 320 ? 320 : v + 10 * 320 * frame;
                run += v * frame;
                CHECK("run-up: the bot jumps", run < 256);
            }
            CHECK("run-up: the take-off frame stays within oly_runUp", run + v * frame <= 256);
            CHECK("run-up: little run-up lost", run >= 256 - err - 4 * 320 * frame);
        }
    }
    // how much run-up fits in front of the bot: the jump needs its flight
    // clear after it, and a run-up too short to get to speed is none
    CHECK("run-up: all of it", OLY_BotRunUpFor(1000, 256, 264) == 256);
    CHECK("run-up: what fits", OLY_BotRunUpFor(400, 256, 264) == 136);
    CHECK("run-up: too short", OLY_BotRunUpFor(300, 256, 264) == 0);
    CHECK("flight", fabsf(OLY_BotFlight(320, 275, 800) - 220) < 0.01f);
}

// O-51: the pure parts of the new pilots
static void TestBotPilotsO51(void) {
    olyBotKeys_t k;
    float v[3], want[2], yaw, t, z, lead;
    int frame, move;

    // the strafe angle: none under what a step keeps, acos(keep / speed) over it
    CHECK("strafe angle under", OLY_BotStrafeAngle(300, 320, 1, 0.025f) == 0);
    CHECK("strafe angle 320", fabsf(OLY_BotStrafeAngle(320, 320, 1, 0.025f) - 12.84f) < 0.05f);
    CHECK("strafe angle no keep", OLY_BotStrafeAngle(320, 320, 50, 0.025f) == 90);
    CHECK("strafe view", OLY_BotStrafeView(10, 1) == 55 && OLY_BotStrafeView(10, -1) == -35);

    // a strafe hop: on the ground jump facing the way; in the air forward and
    // a side key, the wish at the strafe angle off the velocity. A second of
    // VQ3 air (accelerate 1 at 320) from 320 u/s gains speed and keeps going
    // the way it wants
    VectorSet(v, 320, 0, 0);
    OLY_BotStrafeHop(v, qtrue, 30, 2000, 320, 0.025f, 0, &k);
    CHECK("strafe hop ground", k.up == 127 && k.forward == 127 && k.right == 0 && k.yaw == 30);
    for (frame = 0; frame < 40; frame++) {
        float wish, wx, wy, add, step = 320 * 0.025f;

        OLY_BotStrafeHop(v, qfalse, 0, 2000, 320, 0.025f, frame, &k);
        wish = DEG2RAD(k.yaw - 45.0f * (k.right > 0 ? 1 : -1));  // forward and a side key: 45 off the view
        wx = cosf(wish);
        wy = sinf(wish);
        add = 320 - (v[0] * wx + v[1] * wy);
        if (add > 0) {
            v[0] += (step < add ? step : add) * wx;
            v[1] += (step < add ? step : add) * wy;
        }
        CHECK("strafe hop air keys", k.up == 0 && k.forward == 127 && abs(k.right) == 127);
    }
    CHECK("strafe hop gains", sqrtf(v[0] * v[0] + v[1] * v[1]) > 450);
    CHECK("strafe hop keeps its way", fabsf(atan2f(v[1], v[0])) < DEG2RAD(10));
    // past the cap it only turns: the wish at right angles to the velocity
    VectorSet(v, 600, 0, 0);
    OLY_BotStrafeHop(v, qfalse, 20, 500, 320, 0.025f, 0, &k);
    CHECK("strafe hop cap", fabsf(k.yaw - 45.0f) < 0.01f && k.right == -127);

    // a bouncing grenade: ballistic until the floor, then up at 0.65 of the speed
    CHECK("bounce none", fabsf(OLY_BotBounceZ(100, 50, 0, 800, 0.2f) - (100 + 10 - 16)) < 0.01f);
    CHECK("bounce apex", fabsf(OLY_BotBounceZ(100, 0, 0, 800, 0.5f + 0.325f) - 42.25f) < 0.1f);
    for (t = 0; t < 3; t += 0.01f) {
        z = OLY_BotBounceZ(100, 0, 0, 800, t);
        if (z < -0.01f || z > 100.01f) {
            break;
        }
    }
    CHECK("bounce stays over the floor", t >= 3);
    CHECK("bounce no gravity", OLY_BotBounceZ(10, 5, 0, 0, 2) == 20);

    // the jump lead: when a jump of 270 is rise up
    CHECK("lead none", OLY_BotJumpLead(0, 270, 800) == 0);
    lead = OLY_BotJumpLead(32, 270, 800);
    CHECK("lead 32", fabsf(270 * lead - 400 * lead * lead - 32) < 0.01f && lead > 0 && lead < 270.0f / 800);
    CHECK("lead out of reach", OLY_BotJumpLead(50, 270, 800) == -1);

    // slick steering: wish along the velocity it lacks, only as much as needed
    VectorSet(v, 300, 0, 0);
    want[0] = 300;
    want[1] = 0;
    CHECK("slick steer there", OLY_BotSlickSteer(v, want, 320, 0.025f, &yaw) == 0);
    VectorSet(v, 0, 0, 0);
    want[0] = 0;
    want[1] = 300;
    move = OLY_BotSlickSteer(v, want, 320, 0.025f, &yaw);
    CHECK("slick steer full", move == 127 && fabsf(yaw - 90) < 0.01f);
    want[1] = 4;
    move = OLY_BotSlickSteer(v, want, 320, 0.025f, &yaw);
    CHECK("slick steer part", move == 63);
    // from 300 east to 300 north on ice (accelerate 1): there within 1.5 s
    VectorSet(v, 300, 0, 0);
    want[0] = 0;
    want[1] = 300;
    for (frame = 0; frame < 60; frame++) {
        float wx, wy, add, step;

        move = OLY_BotSlickSteer(v, want, 320, 0.025f, &yaw);
        step = 320 * move / 127.0f;  // the wish speed scales with the move
        wx = cosf(DEG2RAD(yaw));
        wy = sinf(DEG2RAD(yaw));
        add = step - (v[0] * wx + v[1] * wy);
        if (add > 0) {
            v[0] += (step * 0.025f < add ? step * 0.025f : add) * wx;
            v[1] += (step * 0.025f < add ? step * 0.025f : add) * wy;
        }
    }
    CHECK("slick steer turns", fabsf(v[0]) < 20 && fabsf(v[1] - 300) < 20);
}


// A run down a long jump runway with a station (O-23), frame by frame: a
// model of bg_pmove's flight on flat ground. hopUntil: the runner hops while
// a hop still lands that far before the line (0: no hops; the bot's rule,
// OLY_BotHopNow, with -1); jumpErr: the bot's early take-off error. Returns
// how the run-up ended, and the landings before the line in *hops.
static olyRunUp_t RunUp(float start, float speed, float frame, float hopUntil, float jumpErr, int *hops) {
    const float jumpVel = 275, gravity = 800;
    float x = start, z = 0, vz = 0, flight = OLY_BotFlight(speed, jumpVel, gravity);
    qboolean onGround = qtrue;
    int n;

    *hops = 0;
    for (n = 0; n < 10000; n++) {
        float x0 = x;
        olyRunUp_t r;

        if (onGround) {
            qboolean hop = hopUntil < 0 ? OLY_BotHopNow(x, speed, flight) : (hopUntil > 0 && x + flight + hopUntil < 0);

            if (hop || OLY_BotJumpNow(x + jumpErr, speed, frame)) {
                onGround = qfalse;
                vz = jumpVel;
            }
        }
        x += speed * frame;
        if (!onGround) {
            z += vz * frame - 0.5f * gravity * frame * frame;
            vz -= gravity * frame;
            if (z <= 0) {
                z = 0;
                onGround = qtrue;
                if (x < 0) {
                    (*hops)++;
                }
            }
        }
        r = OLY_LongJumpRunUp(x0, x, onGround, qfalse);
        if (r != OLY_RUNUP_ON) {
            return r;
        }
    }
    return OLY_RUNUP_ON;
}

// O-23: the long jump with a station. Hops and landings before the line are
// the run-up; the jump in the air over the line is the measured one. O-24:
// no run-up from behind a station's start area.
static void TestRunUpRules(void) {
    float frame, err;
    int hops;

    CHECK("run-up: before the line, on the ground", OLY_LongJumpRunUp(-300, -290, qtrue, qfalse) == OLY_RUNUP_ON);
    CHECK("run-up: a landing before the line is no foul", OLY_LongJumpRunUp(-10, -2, qtrue, qfalse) == OLY_RUNUP_ON);
    CHECK("run-up: in the air before the line", OLY_LongJumpRunUp(-200, -190, qfalse, qfalse) == OLY_RUNUP_ON);
    CHECK("run-up: over the line in the air", OLY_LongJumpRunUp(-5, 3, qfalse, qfalse) == OLY_RUNUP_JUMP);
    CHECK("run-up: on the line on the ground", OLY_LongJumpRunUp(-5, 0, qtrue, qfalse) == OLY_RUNUP_STEPPED);
    CHECK("run-up: past the line on the ground", OLY_LongJumpRunUp(-5, 3, qtrue, qfalse) == OLY_RUNUP_STEPPED);
    CHECK("run-up: over the line wide of the runway", OLY_LongJumpRunUp(-5, 3, qfalse, qtrue) == OLY_RUNUP_WIDE);
    CHECK("run-up: past the line in the air, never over it", OLY_LongJumpRunUp(4, 9, qfalse, qfalse) == OLY_RUNUP_WIDE);

    // a player who hops down the runway and jumps at the line has a jump,
    // after landings before the line; one who walks on over it steps on it
    for (frame = 0.025f; frame <= 0.1f; frame += 0.025f) {
        CHECK("run-up: hops, then the jump over the line",
              RunUp(-1280, 320, frame, 64, 0, &hops) == OLY_RUNUP_JUMP && hops >= 3);
        CHECK("run-up: no jump, stepped on the line", RunUp(-1280, 320, frame, 0, -1000, &hops) == OLY_RUNUP_STEPPED);
        // the bot: hops while one still lands OLY_BOT_HOP_GAP before the
        // line, runs on and jumps over it, with any early take-off error
        for (err = 0; err <= OLY_BOT_JUMP_ERROR; err += 16) {
            CHECK("run-up: the bot hops and jumps over the line",
                  RunUp(-1280, 320, frame, -1, err, &hops) == OLY_RUNUP_JUMP && hops >= 3);
        }
    }
    // O-24: start areas. Behind the area's back the attempt ends; a course's
    // run is only armed inside the start box, so a run from behind it never
    // starts the clock, and leaving the box backwards or sideways disarms
    CHECK("start: at the flag", !OLY_BehindStartArea(0, 64) && !OLY_BehindStartArea(-64, 64));
    CHECK("start: behind the wall", OLY_BehindStartArea(-64.5f, 64) && OLY_BehindStartArea(-400, 64));
    CHECK("start: ahead of the start is not behind it", !OLY_BehindStartArea(2000, 64));
    CHECK("start box: inside", OLY_InStartBox(-48, 0, 96, 144) && OLY_InStartBox(-96, 144, 96, 144) &&
                                   OLY_InStartBox(-1, -144, 96, 144));
    CHECK("start box: from further back, no", !OLY_InStartBox(-97, 0, 96, 144) && !OLY_InStartBox(-600, 0, 96, 144));
    CHECK("start box: out to the side, no", !OLY_InStartBox(-48, 145, 96, 144) && !OLY_InStartBox(-48, -200, 96, 144));
    CHECK("start box: on or past the line, no", !OLY_InStartBox(0, 0, 96, 144) && !OLY_InStartBox(10, 0, 96, 144));
    CHECK("bot hop: not before running speed", !OLY_BotHopNow(-1000, 100, 220));
    CHECK("bot hop: not near the line", !OLY_BotHopNow(-400, 320, 220) && OLY_BotHopNow(-420, 320, 220));
}

// Marks against a personal best, the cl_guid key of players without Steam,
// and the elimination rule that lets one player play alone.

// O-28: the generic parts of the new events, as pure functions: gates,
// penalties, accuracy, hit tests, target paths and the event texts check.
static void TestGenericParts(void) {
    // a gate across +x at x = 100, 64 either side, 128 up and down
    const olyGate_t g = {{100, 0, 24}, 0, 64, 128};
    const olyGate_t course[3] = {{{100, 0, 24}, 0, 64, 0}, {{300, 0, 24}, 0, 64, 0}, {{500, 0, 24}, 0, 64, 0}};
    float a[3] = {90, 10, 24}, b[3] = {110, 12, 24};
    int next;

    CHECK("gate passed", OLY_GateCross(&g, a, b) == OLY_GATE_PASSED);
    b[1] = 80;
    a[1] = 80;
    CHECK("gate passed beside is wide", OLY_GateCross(&g, a, b) == OLY_GATE_WIDE);
    a[1] = b[1] = 1000;
    CHECK("gate plane far away is nothing", OLY_GateCross(&g, a, b) == OLY_GATE_NONE);
    a[1] = b[1] = 0;
    a[2] = b[2] = 24 + 200;
    CHECK("gate passed over is wide", OLY_GateCross(&g, a, b) == OLY_GATE_WIDE);
    a[2] = b[2] = 24;
    CHECK("gate passed backwards is nothing", OLY_GateCross(&g, b, a) == OLY_GATE_NONE);
    a[0] = 50, b[0] = 90;
    CHECK("gate not reached is nothing", OLY_GateCross(&g, a, b) == OLY_GATE_NONE);

    // gates in order: through the first, then past the second's plane beside it, then the third
    next = 0;
    a[0] = 90, b[0] = 110, a[1] = b[1] = 0;
    CHECK("course first gate", OLY_GateStep(course, 3, &next, a, b) == 0 && next == 1);
    a[0] = 290, b[0] = 310, a[1] = b[1] = 100;
    CHECK("course wide of a gate misses it", OLY_GateStep(course, 3, &next, a, b) == 1 && next == 2);
    a[0] = 490, b[0] = 510, a[1] = b[1] = 0;
    CHECK("course last gate", OLY_GateStep(course, 3, &next, a, b) == 0 && next == 3);
    // skipping round the first two gates: the third one counts them missed
    next = 0;
    CHECK("course skipped gates are missed", OLY_GateStep(course, 3, &next, a, b) == 2 && next == 3);
    // a later gate's plane crossed wide is not the next gate's miss
    next = 0;
    a[1] = b[1] = 100;
    CHECK("course wide of a later gate", OLY_GateStep(course, 3, &next, a, b) == 0 && next == 0);

    // penalty seconds on a time, and accuracy
    CHECK("penalty added", OLY_PenaltyTime(10500, 2000) == 12500);
    CHECK("no penalty", OLY_PenaltyTime(10500, 0) == 10500);
    CHECK("penalty capped", OLY_PenaltyTime(0x7ffffff0, 100000) == 0x7ffffffe && 0x7ffffffe < OLY_NO_SCORE);
    CHECK("accuracy", OLY_Accuracy(7, 8) == 87500 && OLY_Accuracy(0, 8) == 0 && OLY_Accuracy(3, 0) == 0);
    CHECK("accuracy at most 100", OLY_Accuracy(9, 8) == 100000);

    // hit tests: a sphere of radius 16 and a box of half side 16, 1000 ahead
    {
        const float eye[3] = {0, 0, 0}, fwd[3] = {1, 0, 0}, up[3] = {0, 0, 1};
        const float c[3] = {1000, 10, 0}, far[3] = {1000, 40, 0}, behind[3] = {-1000, 0, 0};
        float d;

        CHECK("sphere hit", OLY_ShotHits(eye, fwd, 8192, c, OLY_SHAPE_SPHERE, 16, &d) && d > 980 && d < 1000);
        CHECK("sphere missed", !OLY_ShotHits(eye, fwd, 8192, far, OLY_SHAPE_SPHERE, 16, &d));
        CHECK("sphere behind", !OLY_ShotHits(eye, fwd, 8192, behind, OLY_SHAPE_SPHERE, 16, &d));
        CHECK("sphere out of range", !OLY_ShotHits(eye, fwd, 768, c, OLY_SHAPE_SPHERE, 16, &d));
        CHECK("sphere wider (shotgun)", OLY_ShotHits(eye, fwd, 8192, far, OLY_SHAPE_SPHERE, 16 + 1000 * 0.043f, &d));
        CHECK("box hit", OLY_ShotHits(eye, fwd, 8192, c, OLY_SHAPE_BOX, 16, &d) && d == 984);
        CHECK("box missed", !OLY_ShotHits(eye, fwd, 8192, far, OLY_SHAPE_BOX, 16, &d));
        CHECK("box missed shooting up", !OLY_ShotHits(eye, up, 8192, c, OLY_SHAPE_BOX, 16, &d));
        CHECK("box out of range", !OLY_ShotHits(eye, fwd, 900, c, OLY_SHAPE_BOX, 16, &d));
        CHECK("splash on a sphere", OLY_SplashDist(far, c, OLY_SHAPE_SPHERE, 16) == 14);
        CHECK("splash inside", OLY_SplashDist(c, c, OLY_SHAPE_SPHERE, 16) == 0 && OLY_SplashDist(c, c, OLY_SHAPE_BOX, 16) == 0);
        CHECK("splash on a box", OLY_SplashDist(far, c, OLY_SHAPE_BOX, 16) == 14);
    }

    // a path: 100 along x, 100 along y, then back to the start; 100 u/s
    {
        const float o[3] = {0, 0, 0};
        const float path[2][3] = {{100, 0, 0}, {100, 100, 0}};
        const float vel[3] = {100, 0, 400};
        float p[3];

        OLY_PathPos(o, path, 2, 100, 500, p);
        CHECK("path first leg", p[0] == 50 && p[1] == 0);
        OLY_PathPos(o, path, 2, 100, 1500, p);
        CHECK("path second leg", p[0] == 100 && p[1] == 50);
        OLY_PathPos(o, path, 2, 100, (int)((200 + 100 * sqrt(2.0)) * 10) + 500, p);
        CHECK("path loops", fabs(p[0] - 50) < 0.5f && fabs(p[1]) < 0.5f);
        OLY_PathPos(o, path, 0, 100, 500, p);
        CHECK("no path stands still", p[0] == 0 && p[1] == 0);
        OLY_LaunchPos(o, vel, 800, 500, p);
        CHECK("launch", p[0] == 50 && p[2] == 100);
    }

    // every event explains itself (check.sh fails on "bad event" lines)
    CHECK("texts fine", !OLY_TextProblem("Long jump", "Run up, jump, land.", "The rules.", NULL, 72));
    CHECK("texts fine with howto", !OLY_TextProblem("Long jump", "Run up.", "The rules.", "Hop.", 72));
    CHECK("no brief", OLY_TextProblem("Long jump", "", "The rules.", NULL, 72) != NULL);
    CHECK("no rules", OLY_TextProblem("Long jump", "Run.", NULL, NULL, 72) != NULL);
    // "Long jump: " is 11 characters: 61 left for the brief
    CHECK("brief just fits", !OLY_TextProblem("Long jump", "Run up, hop, hop, hop, jump over the line, land in the pit, o",
                                              "The rules.", NULL, 72));
    CHECK("brief too long", OLY_TextProblem("Long jump", "Run up, hop, hop, hop, jump over the line, land in the pit, ok",
                                            "The rules.", NULL, 72) != NULL);
    {
        char rules[512];
        int i;

        rules[0] = '\0';
        for (i = 0; i < 4 * 72 / 6; i++) {
            Q_strcat(rules, sizeof(rules), "words ");  // 6 a word: four full lines
        }
        CHECK("rules on four lines", !OLY_TextProblem("T", "b", rules, NULL, 72));
        Q_strcat(rules, sizeof(rules), "more");
        CHECK("rules on five lines", OLY_TextProblem("T", "b", rules, NULL, 72) != NULL);
    }
    CHECK("howto too long", OLY_TextProblem("T", "b", "r", "Fire the plasma at the wall under your feet while you "
                                            "jump, again and again.", 72) != NULL);
}

// O-31: the weapon movement events' rules (g_oly_ev_weapon.c)
static void TestWeaponEvents(void) {
    // rocket long jump: from standing, in the start circle, behind the line
    CHECK("rjlong fire ok", OLY_WpnStandingFire(10, -80, 0) == OLY_WPN_FIRE_OK);
    CHECK("rjlong standing jump with air strafe", OLY_WpnStandingFire(40, -40, 150) == OLY_WPN_FIRE_OK);
    CHECK("rjlong run-up", OLY_WpnStandingFire(40, -40, 320) == OLY_WPN_FIRE_MOVING);
    CHECK("rjlong out of the circle", OLY_WpnStandingFire(65, -40, 0) == OLY_WPN_FIRE_AWAY);
    CHECK("rjlong on the line", OLY_WpnStandingFire(30, 0, 0) == OLY_WPN_FIRE_PAST_LINE);
    CHECK("rjlong past the line beats the rest", OLY_WpnStandingFire(100, 5, 400) == OLY_WPN_FIRE_PAST_LINE);
    // double rocket: first from the ground (or 400 ms after), second in the air, no third
    CHECK("rjdouble first from the ground", OLY_DoubleRocketFire(0, qtrue, 0, 400) == OLY_RJ2_FIRST);
    CHECK("rjdouble first right after a jump", OLY_DoubleRocketFire(0, qfalse, 400, 400) == OLY_RJ2_FIRST);
    CHECK("rjdouble first too late", OLY_DoubleRocketFire(0, qfalse, 401, 400) == OLY_RJ2_NOT_FROM_GROUND);
    CHECK("rjdouble second in the air", OLY_DoubleRocketFire(1, qfalse, 900, 400) == OLY_RJ2_SECOND);
    CHECK("rjdouble second on the ground", OLY_DoubleRocketFire(1, qtrue, 0, 400) == OLY_RJ2_SECOND_ON_GROUND);
    CHECK("rjdouble third", OLY_DoubleRocketFire(2, qfalse, 900, 400) == OLY_RJ2_TOO_MANY);
    // climbs: the top, a ledge, a fall, the floor before getting off it
    CHECK("climb in the air", OLY_ClimbCheck(qfalse, 500, 24, 500, 792) == OLY_CLIMB_ON);
    CHECK("climb at the top", OLY_ClimbCheck(qtrue, 792, 24, 792, 792) == OLY_CLIMB_TOP);
    CHECK("climb at the top, a hair low", OLY_ClimbCheck(qtrue, 790.5f, 24, 792, 792) == OLY_CLIMB_TOP);
    CHECK("climb on a ledge", OLY_ClimbCheck(qtrue, 280, 24, 400, 1048) == OLY_CLIMB_ON);
    CHECK("climb fell", OLY_ClimbCheck(qtrue, 24, 24, 400, 792) == OLY_CLIMB_FELL);
    CHECK("climb: walking to the wall is no fall", OLY_ClimbCheck(qtrue, 24, 24, 60, 792) == OLY_CLIMB_ON);
    CHECK("climb: grass 8 lower is the floor too", OLY_ClimbCheck(qtrue, 16, 24, 300, 792) == OLY_CLIMB_FELL);
    // plasma climb ledges (O-43): which floor, and which side the way up is
    CHECK("ledges on the ground", OLY_LedgeFloor(24, 24, 160, 6) == 0);
    CHECK("ledges on grass 8 lower", OLY_LedgeFloor(16, 24, 160, 6) == 0);
    CHECK("ledges on floor 1", OLY_LedgeFloor(184, 24, 160, 6) == 1);
    CHECK("ledges on floor 1, a hair low", OLY_LedgeFloor(182.5f, 24, 160, 6) == 1);
    CHECK("ledges on the top floor", OLY_LedgeFloor(984, 24, 160, 6) == 6);
    CHECK("ledges above the top", OLY_LedgeFloor(1400, 24, 160, 6) == 6);
    CHECK("ledges: from the ground, hole 1 is west", OLY_LedgeHoleSide(0) == -1);
    CHECK("ledges: from floor 1, hole 2 is east", OLY_LedgeHoleSide(1) == 1);
    CHECK("ledges: from floor 4, hole 5 is west", OLY_LedgeHoleSide(4) == -1);
    // grenade long jump: the boost belongs to the jump over the line
    CHECK("gjlong boost in the flight", OLY_BoostedJump(5100, 5000));
    CHECK("gjlong boost at the take-off", OLY_BoostedJump(4950, 5000));
    CHECK("gjlong boost on an earlier hop", !OLY_BoostedJump(4800, 5000));
    CHECK("gjlong no boost", !OLY_BoostedJump(0, 5000));
    // rocket and plasma circuit: the strip
    CHECK("rpcombo strip touched", OLY_InStrip(qtrue, 800, 736, 1248));
    CHECK("rpcombo strip flown over", !OLY_InStrip(qfalse, 800, 736, 1248));
    CHECK("rpcombo before the strip", !OLY_InStrip(qtrue, 735, 736, 1248));
    CHECK("rpcombo after the strip", !OLY_InStrip(qtrue, 1249, 736, 1248));
    // rocket tunnel: 128 m in 8 s is 16 m/s
    CHECK("rjtunnel 16 m/s", OLY_AverageSpeedScore(4096, 8000) == 16000);
    CHECK("rjtunnel 12.8 m/s", OLY_AverageSpeedScore(4096, 10000) == 12800);
    CHECK("rjtunnel rounds", OLY_AverageSpeedScore(4096, 7000) == 18286);
    CHECK("rjtunnel no time", OLY_AverageSpeedScore(4096, 0) == 0);
}

// O-57: the bobsleigh bot's path helpers
static void TestBobPilot(void) {
    static const float path[3][3] = {{0, 0, 100}, {1000, 0, 50}, {1000, 1000, 0}};
    float aim[3], dir[2], side, sideVel, o[3] = {200, 30, 90}, v[3] = {500, -40, 0};
    int forward;

    CHECK("path aim none", OLY_PathAim(path, 0, o, 100, aim) == -1);
    CHECK("path aim on", OLY_PathAim(path, 3, o, 300, aim) == 0 && fabsf(aim[0] - 500) < 0.01f &&
                             fabsf(aim[1]) < 0.01f && fabsf(aim[2] - 75) < 0.01f);
    // round the corner, and past the end along the last stretch
    VectorSet(o, 900, 0, 60);
    CHECK("path aim corner", OLY_PathAim(path, 3, o, 300, aim) == 1 && fabsf(aim[0] - 1000) < 0.01f &&
                                 fabsf(aim[1] - 200) < 0.01f);
    VectorSet(o, 1000, 900, 0);
    CHECK("path aim past end", OLY_PathAim(path, 3, o, 300, aim) == 2 && fabsf(aim[1] - 1200) < 0.01f);
    // beside: left of the first stretch, drifting right
    VectorSet(o, 200, 30, 90);
    CHECK("path beside", OLY_PathBeside(path, 3, o, v, dir, &side, &sideVel) && fabsf(dir[0] - 1) < 0.001f &&
                             fabsf(side - 30) < 0.01f && fabsf(sideVel + 40) < 0.01f);
    CHECK("path beside short", !OLY_PathBeside(path, 1, o, v, dir, &side, &sideVel));
    // the wish: slow pushes at the aim; far left drifting right too slowly pushes right; on the line strafes
    CHECK("bob slow", OLY_BobWishYaw(0, 20, 100, 0, 0, 320, 1100, &forward) == 20 && forward == 127);
    CHECK("bob push right", OLY_BobWishYaw(0, 0, 800, 300, 0, 320, 1100, &forward) == -90);
    CHECK("bob push left", OLY_BobWishYaw(0, 0, 800, -300, 0, 320, 1100, &forward) == 90);
    CHECK("bob strafe", fabsf(OLY_BobWishYaw(0, 0, 800, 0, 0, 320, 1100, &forward)) ==
                            OLY_SlickStrafeAngle(800, 320, 1100) && forward == 127);
    CHECK("bob coast", OLY_BobWishYaw(0, 5, 1200, 0, 0, 320, 1100, &forward) == 5 && forward == 0);
}

static void TestMarkRules(void) {
    TestBobPilot();
    TestPhysics();
    TestBotRules();
    TestBotPilots();
    TestBotPilotsO51();
    TestRunUpRules();
    TestGenericParts();
    TestWeaponEvents();
    // cl_guid: exactly 32 hex digits; the id is the first 16
    CHECK("guid id", OLY_GuidId("0123456789ABCDEF0123456789abcdef") == 0x0123456789abcdefull);
    CHECK("guid id", OLY_GuidId("fedcba98765432100000000000000000") == 0xfedcba9876543210ull);
    CHECK("guid rejects empty", OLY_GuidId("") == 0 && OLY_GuidId(NULL) == 0);
    CHECK("guid rejects short", OLY_GuidId("0123456789abcdef0123456789abcde") == 0);
    CHECK("guid rejects long", OLY_GuidId("0123456789abcdef0123456789abcdef0") == 0);
    CHECK("guid rejects non-hex", OLY_GuidId("0123456789abcdef0123456789abcdeg") == 0);
    CHECK("guid rejects a path", OLY_GuidId("../../../../etc/passwd/0123456789") == 0);
    CHECK("guid rejects a zero id", OLY_GuidId("0000000000000000ffffffffffffffff") == 0);

    // the difference is between the marks as shown
    ExpectDelta(7429, 7101, 2, "+0.32");
    ExpectDelta(7425, 7099, 2, "+0.33");  // 7.42 - 7.09, not 0.326 cut to 0.32
    ExpectDelta(7100, 7420, 2, "-0.32");
    ExpectDelta(7105, 7101, 2, "+0.00");
    ExpectDelta(10500, 10200, 3, "+0.300");
    ExpectDelta(9950, 10200, 3, "-0.250");
    ExpectDelta(12000, 15000, 0, "-3");
    ExpectDelta(31260, 30010, 1, "+1.2");
    ExpectDelta(165320, 7100, 2, "+158.22");

    // elimination: alone, the round goes on until the player falls or time runs out
    CHECK("elim alone plays on", !OLY_ElimOver(1, 1));
    CHECK("elim alone ends on a fall", OLY_ElimOver(1, 0));
    CHECK("elim ends at the last one standing", OLY_ElimOver(2, 1) && OLY_ElimOver(5, 1));
    CHECK("elim goes on with two left", !OLY_ElimOver(2, 2) && !OLY_ElimOver(5, 2));
    CHECK("elim ends when nobody is left", OLY_ElimOver(3, 0));

    // everyone's personal bests: best first, players with none last, ties in order
    {
        const int dist[] = {6900, OLY_NO_SCORE, 7420, 6900, OLY_NO_SCORE};
        const int time[] = {10500, OLY_NO_SCORE, 9900, 11000};
        int order[5];

        OLY_SortPBs(order, dist, 5, qtrue);
        CHECK("pb list best first", order[0] == 2 && order[1] == 0 && order[2] == 3);
        CHECK("pb list none last", order[3] == 1 && order[4] == 4);
        OLY_SortPBs(order, time, 4, qfalse);
        CHECK("pb list lower is better", order[0] == 2 && order[1] == 0 && order[2] == 3 && order[3] == 1);
    }

    // chat lines: wrapped at spaces or between list items, colour codes take no room
    {
        const char *items[] = {"^1Alice^7 7.42 m", "Bob^7 6.90 m", "Carol^7 none"};
        char out[256];

        OLY_JoinList("PBs:", items, 3, 80, out, sizeof(out));
        CHECK("pb list one line", !strcmp(out, "PBs: ^1Alice^7 7.42 m, Bob^7 6.90 m, Carol^7 none"));
        OLY_JoinList("PBs:", items, 3, 30, out, sizeof(out));
        CHECK("pb list splits between items", !strcmp(out, "PBs: ^1Alice^7 7.42 m, Bob^7 6.90 m\nCarol^7 none"));
        OLY_WrapText("^3Long^7 jump:  run up and jump", 10, out, sizeof(out));
        CHECK("rules wrap at spaces", !strcmp(out, "^3Long^7 jump:\nrun up and\njump"));
        OLY_WrapText("a verylongwordhere b", 6, out, sizeof(out));
        CHECK("rules keep a long word whole", !strcmp(out, "a\nverylongwordhere\nb"));
    }

    // one chat line: cut at a space with "...", colour codes take no room
    {
        char out[256];

        OLY_CutLine("Run up, jump before the line.", 40, out, sizeof(out));
        CHECK("cut line fits", !strcmp(out, "Run up, jump before the line."));
        OLY_CutLine("Run up, jump before the line.", 20, out, sizeof(out));
        CHECK("cut line at a space", !strcmp(out, "Run up, jump..."));
        OLY_CutLine("^3Long^7 jump: run up", 17, out, sizeof(out));
        CHECK("cut line colour codes", !strcmp(out, "^3Long^7 jump: run up"));
        OLY_CutLine("^3Long^7 jump: run up and jump", 13, out, sizeof(out));
        CHECK("cut line colour codes cut", !strcmp(out, "^3Long^7 jump:..."));
        OLY_CutLine("averyveryverylongword", 10, out, sizeof(out));
        CHECK("cut line a long word", !strcmp(out, "averyve..."));
        OLY_CutLine("", 10, out, sizeof(out));
        CHECK("cut line empty", !strcmp(out, ""));
        OLY_CutLine("Run up, jump before the line.", 20, out, 8);
        CHECK("cut line small buffer", strlen(out) == 7);
    }

    // the PBs on one line: what does not fit is counted
    {
        const char *items[] = {"^1Alice^7 7.42 m", "Bob^7 6.90 m", "Carol^7 none", "Dave^7 none"};
        char out[256];

        OLY_JoinListLine("PBs:", items, 4, 80, out, sizeof(out));
        CHECK("pb line all fit", !strcmp(out, "PBs: ^1Alice^7 7.42 m, Bob^7 6.90 m, Carol^7 none, Dave^7 none"));
        OLY_JoinListLine("PBs:", items, 4, 40, out, sizeof(out));
        CHECK("pb line counts the rest", !strcmp(out, "PBs: ^1Alice^7 7.42 m, Bob^7 6.90 m +2 more"));
        CHECK("pb line fits", Q_PrintStrlen(out) <= 40);
        OLY_JoinListLine("PBs:", items, 4, 20, out, sizeof(out));
        CHECK("pb line none fit", !strcmp(out, "PBs: +4 more"));
        OLY_JoinListLine("PBs:", items, 1, 20, out, sizeof(out));
        CHECK("pb line one", !strcmp(out, "PBs: ^1Alice^7 7.42 m"));
        OLY_JoinListLine("PBs:", items, 0, 20, out, sizeof(out));
        CHECK("pb line nobody", !strcmp(out, ""));
    }

    // the intro chat: at most three lines, none wider than the chat line
    {
        char out[1024], line[256];
        const char *p, *nl;
        int lines;

        lines = OLY_IntroChat("Long jump", "Run up, jump before the line, land in the pit.",
                              "^3Format:^7 120 seconds, as many attempts as you like; your best counts.",
                              "^3PBs:^7 Alice^7 7.42 m, Bob^7 none", 72, out, sizeof(out));
        CHECK("intro chat three lines", lines == 3);
        CHECK("intro chat text",
              !strcmp(out, "^3Long jump:^7 Run up, jump before the line, land in the pit.\n"
                           "^3Format:^7 120 seconds, as many attempts as you like; your best counts.\n"
                           "^3PBs:^7 Alice^7 7.42 m, Bob^7 none\n"));
        // an elimination keeps no PBs: two lines
        lines = OLY_IntroChat("Ice platform", "Last one standing.", "^3Format:^7 elimination, 90 seconds.", "",
                              72, out, sizeof(out));
        CHECK("intro chat no pbs", lines == 2 && !strcmp(out, "^3Ice platform:^7 Last one standing.\n"
                                                              "^3Format:^7 elimination, 90 seconds.\n"));
        // whatever comes in, three lines of at most 72 visible characters
        lines = OLY_IntroChat("Jump pad long jump",
                              "Stand at the start flag, run onto the jump pad and air strafe as far as you can.",
                              "^3Format:^7 3 heats of 20 seconds, everyone starts on GO; your best counts, really.",
                              "^3PBs:^7 a very long list of players that goes on and on and on and on and on",
                              72, out, sizeof(out));
        CHECK("intro chat long parts", lines == 3);
        for (p = out, lines = 0; *p; p = nl + 1, lines++) {
            nl = strchr(p, '\n');
            CHECK("intro chat lines end", nl != NULL);
            Q_strncpyz(line, p, (int)(nl - p) + 1 < (int)sizeof(line) ? (int)(nl - p) + 1 : (int)sizeof(line));
            CHECK("intro chat line width", Q_PrintStrlen(line) <= 72 && Q_PrintStrlen(line) > 0);
        }
        CHECK("intro chat line count", lines == 3);
    }

    // oly_cur: written by the game, read back by the cgame
    {
        char cur[MAX_STRING_CHARS];
        cgOlympicsCur_t got;

        OLY_FormatCur(cur, sizeof(cur), "longjump", "m", 2, qtrue, "active", "Long jump", 0, NULL);
        CHECK("oly_cur text", !strcmp(cur, "longjump\\m\\2\\1\\active\\Long jump\\0\\"));
        CHECK("oly_cur reads back", CG_OlympicsParseCur(cur, &got) && !strcmp(got.event, "longjump") &&
                                        !strcmp(got.unit, "m") && got.decimals == 2 && got.higherIsBetter &&
                                        !strcmp(got.phase, "active") && !strcmp(got.title, "Long jump"));
        OLY_FormatCur(cur, sizeof(cur), "sprint", "s", 3, qfalse, "intro", "Sprint final", 0, NULL);
        CHECK("oly_cur lower is better", CG_OlympicsParseCur(cur, &got) && !got.higherIsBetter && got.decimals == 3);
        OLY_FormatCur(cur, sizeof(cur), NULL, "m", 2, qtrue, "idle", "x", 0, NULL);
        CHECK("oly_cur no event", !strcmp(cur, "") && !CG_OlympicsParseCur(cur, &got));
        // a backslash in a field would shift the others: it never gets through
        OLY_FormatCur(cur, sizeof(cur), "longjump", "m", 2, qtrue, "active", "Long\\jump", 0, NULL);
        CHECK("oly_cur no backslash in fields", CG_OlympicsParseCur(cur, &got) && !strcmp(got.title, "Long/jump"));

        // O-40: the phase's end, for the HUD's countdown, and a heat's clock
        OLY_FormatCur(cur, sizeof(cur), "longjump", "m", 2, qtrue, "practice", "Long jump", 61000, "");
        CHECK("oly_cur end text", !strcmp(cur, "longjump\\m\\2\\1\\practice\\Long jump\\61000\\"));
        CHECK("oly_cur end reads back", CG_OlympicsParseCur(cur, &got) && got.end == 61000 && !got.heat &&
                                            !strcmp(got.title, "Long jump"));
        OLY_FormatCur(cur, sizeof(cur), "sprint", "s", 3, qfalse, "active", "Sprint final", 90000, "2/3/1");
        CHECK("oly_cur heat reads back", CG_OlympicsParseCur(cur, &got) && got.end == 90000 && got.heat == 2 &&
                                             got.heats == 3 && got.heatRunning);
        OLY_FormatCur(cur, sizeof(cur), "sprint", "s", 3, qfalse, "active", "Sprint final", -4200, "1/3/0");
        CHECK("oly_cur paused", CG_OlympicsParseCur(cur, &got) && got.end == -4200 && got.heat == 1 && !got.heatRunning);
        // an empty title keeps the end in its place
        OLY_FormatCur(cur, sizeof(cur), "strafe", "m/s", 1, qtrue, "intro", "", 15000, NULL);
        CHECK("oly_cur no title", CG_OlympicsParseCur(cur, &got) && !got.title[0] && got.end == 15000);
        // a server before O-40: no end, no countdown
        CHECK("oly_cur old server", CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &got) &&
                                        !got.end && !got.heat);
    }

    // O-40: the scoreboard (olyboard), written by the game, read by the cgame
    {
        char board[OLY_BOARD_SIZE], pbuf[32];
        static cgOlympicsBoard_t got;
        olyBoardRow_t row;
        int marks[6] = {8120, 7900, 7900, OLY_NO_SCORE, OLY_NO_SCORE, 7000};
        int teams[6] = {2, 1, 1, 0, 0, 0}, teamMarks[6] = {41000, 41000, 43000, 43000, OLY_NO_SCORE, 44000};
        int teamOf[6] = {2, 2, 1, 1, 3, 3}, places[6];
        int i;

        // places: 1, 2, 3 as the podium ranks; no mark: 0
        OLY_BoardPlaces(marks, NULL, 4, places);
        CHECK("board places", places[0] == 1 && places[1] == 2 && places[2] == 3 && places[3] == 0);
        // a team event: teammates share the team's place, which counts teams
        OLY_BoardPlaces(teamMarks, teamOf, 6, places);
        CHECK("board team places", places[0] == 1 && places[1] == 1 && places[2] == 2 && places[3] == 2 &&
                                       places[4] == 0 && places[5] == 3);
        (void)teams;

        OLY_FormatBoardHeader(board, sizeof(board), 0, 8450, "Ann\\\"x", 0, 0);
        CHECK("board header", !strcmp(board, "1\\0\\8450\\Ann''x\\0\\0"));
        memset(&row, 0, sizeof(row));
        row.place = 1;
        row.client = 3;
        row.mark = 8120;
        row.pb = 8300;
        CHECK("board row", OLY_AppendBoardRow(board, sizeof(board), &row, 0));
        row.place = 0;
        row.client = 5;
        row.mark = OLY_NO_SCORE;
        row.pb = OLY_NO_SCORE;
        CHECK("board row no mark", OLY_AppendBoardRow(board, sizeof(board), &row, 0));
        row.place = 2;
        row.client = -1;
        row.mark = 7000;
        row.medal = 0;
        row.name = "Bob the; \"Left\"";
        CHECK("board row left", OLY_AppendBoardRow(board, sizeof(board), &row, 0));
        CHECK("board text", !strcmp(board, "1\\0\\8450\\Ann''x\\0\\0\\1 3 8120 8300 0 0\\0 5 - - 0 0"
                                           "\\2 -1 7000 - 0 0 Bob the' 'Left'"));
        CHECK("board no quote or ;", !strchr(board, '"') && !strchr(board, ';'));
        CHECK("board reads back", CG_OlympicsParseBoard(board, &got) && got.record == 8450 &&
                                      !strcmp(got.recordName, "Ann''x") && got.numRows == 3 && !got.legs);
        CHECK("board row 1", got.rows[0].place == 1 && got.rows[0].client == 3 && got.rows[0].mark == 8120 &&
                                 got.rows[0].pb == 8300 && !got.rows[0].medal);
        CHECK("board row 2", got.rows[1].place == 0 && got.rows[1].client == 5 &&
                                 got.rows[1].mark == CG_OLY_NO_MARK && got.rows[1].pb == CG_OLY_NO_MARK);
        CHECK("board row left", got.rows[2].client == -1 && got.rows[2].mark == 7000 &&
                                    !strcmp(got.rows[2].name, "Bob the' 'Left'"));

        // a combined event: points per leg, the total is their sum; medals and teams
        OLY_FormatBoardHeader(board, sizeof(board), OLY_BOARD_TEAMS | OLY_BOARD_UNVERIFIED, OLY_NO_SCORE, "nobody", 5, 2);
        CHECK("board header no record", !strcmp(board, "1\\3\\-\\\\5\\2"));
        memset(&row, 0, sizeof(row));
        row.place = 1;
        row.client = 0;
        row.mark = 12345;
        row.pb = OLY_NO_SCORE;
        row.team = 2;
        row.medal = 1;
        for (i = 0; i < 5; i++) {
            row.points[i] = 100 * (i + 1);
        }
        CHECK("board legs row", OLY_AppendBoardRow(board, sizeof(board), &row, 5));
        CHECK("board legs reads back", CG_OlympicsParseBoard(board, &got) && got.legs == 5 && got.curLeg == 2 &&
                                           (got.flags & CG_OLY_BOARD_TEAMS) && (got.flags & CG_OLY_BOARD_UNVERIFIED) &&
                                           got.record == CG_OLY_NO_MARK && got.numRows == 1 &&
                                           got.rows[0].team == 2 && got.rows[0].medal == 1 &&
                                           got.rows[0].points[4] == 500 && CG_OlympicsBoardTotal(&got, &got.rows[0]) == 1500);

        // the board fits a server command: rows that would not fit are left out
        OLY_FormatBoardHeader(board, sizeof(board), 0, 8450, "Ann", 5, 0);
        memset(&row, 0, sizeof(row));
        row.client = -1;
        row.name = "A rather long player name here!!";
        row.mark = 123456789;
        row.pb = 123456789;
        for (i = 0; i < 5; i++) {
            row.points[i] = 1000;
        }
        for (i = 0; i < OLY_BOARD_MAX_ROWS && OLY_AppendBoardRow(board, sizeof(board), &row, 5); i++) {
        }
        CHECK("board size", i < OLY_BOARD_MAX_ROWS && (int)strlen(board) < OLY_BOARD_SIZE &&
                                (int)strlen(va("olyboard \"%s\"", board)) <= 1022);
        CHECK("board cut reads back", CG_OlympicsParseBoard(board, &got) && got.numRows == i);
        // empty (between rounds) and unknown versions are no board
        CHECK("board empty", !CG_OlympicsParseBoard("", &got) && !got.numRows);
        CHECK("board version", !CG_OlympicsParseBoard("2\\0\\-\\\\0\\0\\1 0 1 - 0 0", &got));
        // a bad row is skipped
        CHECK("board bad row", CG_OlympicsParseBoard("1\\0\\-\\\\0\\0\\1 0\\2 1 500 - 0 0", &got) &&
                                   got.numRows == 1 && got.rows[0].place == 2);

        CG_OlympicsPlaceText(1, pbuf, sizeof(pbuf));
        CHECK("place 1st", !strcmp(pbuf, "1st"));
        CG_OlympicsPlaceText(12, pbuf, sizeof(pbuf));
        CHECK("place 12th", !strcmp(pbuf, "12th"));
        CG_OlympicsPlaceText(23, pbuf, sizeof(pbuf));
        CHECK("place 23rd", !strcmp(pbuf, "23rd"));
        CG_OlympicsPlaceText(0, pbuf, sizeof(pbuf));
        CHECK("place none", !strcmp(pbuf, "-"));
    }
}

// O-29, course events: the pure rules of the 200 m (no jumps), the slalom
// (gates beside the poles, touches) and the obstacle course (falls and
// checkpoints), with the stadium's numbers (venues/circuit.py).

// Walks from a to b in 8 u steps through a course's gates; returns the gates missed.
static int WalkGates(const olyGate_t *gates, int n, int *next, const float *a, const float *b) {
    float p[3], q[3];
    int k, steps, missed = 0;

    steps = (int)(sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])) / 8) + 1;
    VectorCopy(a, p);
    for (k = 1; k <= steps; k++) {
        q[0] = a[0] + (b[0] - a[0]) * k / steps;
        q[1] = a[1] + (b[1] - a[1]) * k / steps;
        q[2] = a[2] + (b[2] - a[2]) * k / steps;
        missed += OLY_GateStep(gates, n, next, p, q);
        VectorCopy(q, p);
    }
    return missed;
}

static void TestCourseEvents(void) {
    olyGate_t slalom[10];
    float a[3], b[3];
    int k, next, missed;

    // 200 m: a jump is going up off the ground; a step down or up is not
    CHECK("run: a jump", OLY_RunJumped(qfalse, 270));
    CHECK("run: on the ground", !OLY_RunJumped(qtrue, 270));
    CHECK("run: walking off an edge", !OLY_RunJumped(qfalse, -120));
    CHECK("run: a small bump", !OLY_RunJumped(qfalse, OLY_RUN_JUMP_VZ));

    // slalom: 10 poles on x 3584, every 384 from y 7808; gates 128 west and
    // east by turns, 120 either side
    for (k = 0; k < 10; k++) {
        slalom[k].origin[0] = 3584 + (k % 2 ? 128 : -128);
        slalom[k].origin[1] = 7808 + 384 * k;
        slalom[k].origin[2] = 24;
        slalom[k].yaw = 90;
        slalom[k].width = 120;
        slalom[k].height = 0;
    }
    // weaving through each gate's middle: none missed
    next = missed = 0;
    VectorSet(a, 3584, 7296, 24);
    for (k = 0; k < 10; k++) {
        VectorCopy(slalom[k].origin, b);
        missed += WalkGates(slalom, 10, &next, a, b);
        VectorCopy(b, a);
        b[1] += 1;  // a step past the gate's line
        missed += WalkGates(slalom, 10, &next, a, b);
        VectorCopy(b, a);
    }
    VectorSet(b, 3584, 11776, 24);
    missed += WalkGates(slalom, 10, &next, a, b);
    CHECK("slalom: weaving misses no gate", missed == 0 && next == 10);
    // straight down the east side: every west gate is missed, 10 s
    next = 0;
    VectorSet(a, 3584 + 128, 7296, 24);
    VectorSet(b, 3584 + 128, 11776, 24);
    missed = WalkGates(slalom, 10, &next, a, b);
    CHECK("slalom: straight down one side misses 5", missed == 5 && next == 10);
    CHECK("slalom: 5 missed gates cost 10 s", OLY_PenaltyTime(14000, missed * OLY_SLALOM_PENALTY) == 24000);
    // straight down the west edge of the lane, 248 out: still beside the east gates
    next = 0;
    VectorSet(a, 3584 - 248, 7296, 24);
    VectorSet(b, 3584 - 248, 11776, 24);
    CHECK("slalom: the lane's edge misses 5", WalkGates(slalom, 10, &next, a, b) == 5);
    // a touch counts once, when it begins
    CHECK("slalom: a touch begins", OLY_TouchBegins(qtrue, qfalse));
    CHECK("slalom: rubbing along is the same touch", !OLY_TouchBegins(qtrue, qtrue));
    CHECK("slalom: no touch", !OLY_TouchBegins(qfalse, qtrue) && !OLY_TouchBegins(qfalse, qfalse));

    // obstacles: the deck is 120 over the pit (a standing origin of 144);
    // in the pit (24) is a fall, a 40 u step down is not; in the air is not yet
    CHECK("obstacles: in the pit", OLY_FellOff(qtrue, 24, 144));
    CHECK("obstacles: falling, not landed", !OLY_FellOff(qfalse, 24, 144));
    CHECK("obstacles: on the deck", !OLY_FellOff(qtrue, 144, 144));
    CHECK("obstacles: a step down", !OLY_FellOff(qtrue, 104, 144));
    CHECK("obstacles: back to the start's checkpoint", OLY_LastCheckpoint(0) == -1);
    CHECK("obstacles: back to the last gate passed", OLY_LastCheckpoint(3) == 2);
    // the tunnel's gate: 48 wide inside, 24 above and below a standing origin
    {
        const olyGate_t tunnel = {{4352, 10720, 144}, 90, 48, 24};

        VectorSet(a, 4352, 10700, 144);
        VectorSet(b, 4352, 10740, 144);
        CHECK("obstacles: through the tunnel", OLY_GateCross(&tunnel, a, b) == OLY_GATE_PASSED);
        a[2] = b[2] = 144 + 128;
        CHECK("obstacles: over the tunnel misses it", OLY_GateCross(&tunnel, a, b) == OLY_GATE_WIDE);
    }
}

// O-30, the movement jumps: their pure rules (g_oly_ev_jump.c)
// O-33: team forming, team medals, the pentathlon's points table, relay legs
static void TestTeamEvents(void) {
    int pb[64], teamOf[64], medal[16], team[16], sum[OLY_MAX_TEAMS + 1], size[OLY_MAX_TEAMS + 1];
    float rnd[64];
    qboolean bot[16];
    int n, i, k;

    // how many teams: none alone, one of 2 or 3 against the clock, then 2 or more of 2 to 4
    CHECK("teams of 0", OLY_TeamCount(0) == 0);
    CHECK("teams of 1", OLY_TeamCount(1) == 0);
    CHECK("teams of 2", OLY_TeamCount(2) == 1);
    CHECK("teams of 3", OLY_TeamCount(3) == 1);
    CHECK("teams of 4", OLY_TeamCount(4) == 2);
    CHECK("teams of 5", OLY_TeamCount(5) == 2);
    CHECK("teams of 8", OLY_TeamCount(8) == 2);
    CHECK("teams of 9", OLY_TeamCount(9) == 3);
    CHECK("teams of 13", OLY_TeamCount(13) == 4);
    CHECK("teams of 64", OLY_TeamCount(64) == 16);
    // every team 2 to 4, sizes one apart at most, everyone in one
    for (n = 2; n <= 64; n++) {
        for (i = 0; i < n; i++) {
            pb[i] = (i % 3) ? 10000 + i * 37 % 1000 : OLY_NO_SCORE;
            rnd[i] = (float)((i * 7919) % 101) / 101.0f;
        }
        k = OLY_FormTeams(pb, rnd, n, qfalse, teamOf);
        CHECK("forming gives the team count", k == OLY_TeamCount(n));
        memset(size, 0, sizeof(size));
        for (i = 0; i < n; i++) {
            CHECK("everyone in a team", teamOf[i] >= 1 && teamOf[i] <= k);
            size[teamOf[i]]++;
        }
        for (i = 1; i <= k; i++) {
            CHECK("a team of 2 to 4", size[i] >= 2 && size[i] <= OLY_TEAM_MAX);
            CHECK("sizes one apart", size[i] - size[k] <= 1 && size[i] >= size[k]);
            CHECK("the size rule", size[i] == OLY_TeamSize(n, k, i - 1));
        }
    }
    // snake draft: PBs 1..8 s (lower is better) make 1+4+5+8 against 2+3+6+7
    for (i = 0; i < 8; i++) {
        pb[i] = (8 - i) * 1000;  // listed slowest first: the order must come from the PBs
        rnd[i] = 0;
    }
    CHECK("eight make two teams", OLY_FormTeams(pb, rnd, 8, qfalse, teamOf) == 2);
    memset(sum, 0, sizeof(sum));
    for (i = 0; i < 8; i++) {
        sum[teamOf[i]] += pb[i] / 1000;
    }
    CHECK("snake: fastest in team 1", teamOf[7] == 1);
    CHECK("snake: 2nd and 3rd in team 2", teamOf[6] == 2 && teamOf[5] == 2);
    CHECK("snake: balanced sums", sum[1] == 18 && sum[2] == 18);
    // higher is better: the best mark first
    for (i = 0; i < 4; i++) {
        pb[i] = (i + 1) * 1000;
    }
    OLY_FormTeams(pb, rnd, 4, qtrue, teamOf);
    CHECK("higher is better: best and worst together", teamOf[3] == 1 && teamOf[0] == 1 && teamOf[2] == 2);
    // no PB (and bots): after those with one, in the random draw's order
    pb[0] = OLY_NO_SCORE, pb[1] = 5000, pb[2] = OLY_NO_SCORE, pb[3] = 9000, pb[4] = OLY_NO_SCORE;
    rnd[0] = 0.9f, rnd[2] = 0.1f, rnd[4] = 0.5f;
    OLY_FormTeams(pb, rnd, 5, qfalse, teamOf);
    // order: 1 (5 s), 3 (9 s), 2 (draw 0.1), 4 (0.5), 0 (0.9); teams of 3 and 2; snake 1 2 2 1 1
    CHECK("unknowns after the known", teamOf[1] == 1 && teamOf[3] == 2 && teamOf[2] == 2 && teamOf[4] == 1 &&
                                          teamOf[0] == 1);
    CHECK("one player: no teams", OLY_FormTeams(pb, rnd, 1, qfalse, teamOf) == 0 && teamOf[0] == 0);

    // team medals: three teams of two people, ranked by the team's mark
    for (i = 0; i < 6; i++) {
        team[i] = 1 + i / 2;
        bot[i] = qfalse;
    }
    CHECK("team medals given", OLY_AssignTeamMedals(team, bot, 6, qtrue, 2, medal));
    CHECK("teammates share the medal", medal[0] == 1 && medal[1] == 1 && medal[2] == 2 && medal[3] == 2 &&
                                           medal[4] == 3 && medal[5] == 3);
    // a bot in a team takes none; a team of bots only takes no place
    team[0] = 3, team[1] = 3, team[2] = 1, team[3] = 1, team[4] = 2, team[5] = 2;
    bot[0] = bot[1] = qtrue;
    bot[3] = qtrue;
    CHECK("team medals with bots", OLY_AssignTeamMedals(team, bot, 6, qtrue, 2, medal));
    CHECK("bot team skipped, bot member none", medal[0] == 0 && medal[1] == 0 && medal[2] == 1 && medal[3] == 0 &&
                                                   medal[4] == 2 && medal[5] == 2);
    // one team alone (against the clock), a short round, too few people: none
    for (i = 0; i < 3; i++) {
        team[i] = 1;
        bot[i] = qfalse;
    }
    CHECK("one team: no medals", !OLY_AssignTeamMedals(team, bot, 3, qtrue, 2, medal) && !medal[0]);
    team[2] = 2;
    CHECK("cut short: no medals", !OLY_AssignTeamMedals(team, bot, 3, qfalse, 2, medal));
    CHECK("too few people: no medals", !OLY_AssignTeamMedals(team, bot, 3, qtrue, 4, medal));
    // more than three teams: the fourth gets none
    for (i = 0; i < 8; i++) {
        team[i] = 1 + i / 2;
        bot[i] = qfalse;
    }
    OLY_AssignTeamMedals(team, bot, 8, qtrue, 2, medal);
    CHECK("fourth team none", medal[5] == 3 && medal[6] == 0 && medal[7] == 0);

    // pentathlon: the table matches the legs, B is 0 points and R 1000
    {
        char legs[] = OLY_PENTATHLON_LEGS;
        char *p = strtok(legs, " ");

        for (i = 0; i < OLY_PENTATHLON_NUM; i++, p = strtok(NULL, " ")) {
            const olyPointsRow_t *row = &olyPentathlonTable[i];

            CHECK("a leg per row", p && !strcmp(p, row->event) && OLY_PentathlonRow(p) == row);
            CHECK("B gives 0", OLY_Points(row, row->zero) == 0);
            CHECK("R gives 1000", OLY_Points(row, row->ref) == 1000);
            CHECK("worse than B gives 0", OLY_Points(row, row->higherIsBetter ? row->zero - 500 : row->zero + 500) == 0);
            CHECK("no mark gives 0", OLY_Points(row, OLY_NO_SCORE) == 0);
            CHECK("better than R gives more",
                  OLY_Points(row, row->higherIsBetter ? row->ref + 500 : row->ref - 500) > 1000);
        }
        CHECK("five legs", p == NULL);
    }
    CHECK("longjump 5 m", OLY_Points(OLY_PentathlonRow("longjump"), 5000) == 353);
    CHECK("hurdles 10 s", OLY_Points(OLY_PentathlonRow("hurdles"), 10000) == 604);
    CHECK("circlejump 6 m", OLY_Points(OLY_PentathlonRow("circlejump"), 6000) == 353);
    CHECK("flickrail 30 s", OLY_Points(OLY_PentathlonRow("flickrail"), 30000) == 253);
    CHECK("rjlong 8 m", OLY_Points(OLY_PentathlonRow("rjlong"), 8000) == 420);
    CHECK("not a leg", OLY_PentathlonRow("sprint") == NULL && OLY_Points(NULL, 5000) == 0);
    // time saved is worth more near the top (exponent over 1)
    CHECK("hurdles: 9 to 8 s beats 15 to 14 s",
          OLY_Points(OLY_PentathlonRow("hurdles"), 8000) - OLY_Points(OLY_PentathlonRow("hurdles"), 9000) >
              OLY_Points(OLY_PentathlonRow("hurdles"), 14000) - OLY_Points(OLY_PentathlonRow("hurdles"), 15000));

    // relay: legs go round the team; a team of 3 among teams of 4 runs its first again
    CHECK("relay leg 1", OLY_RelayRunner(0, 4) == 0);
    CHECK("relay leg 4 of a team of 3", OLY_RelayRunner(3, 3) == 0);
    CHECK("relay no team", OLY_RelayRunner(0, 0) == -1);
    // team trial: alive while enough can still come in
    CHECK("trial alive", OLY_TeamTrialAlive(1, 2, 3));
    CHECK("trial over", !OLY_TeamTrialAlive(1, 1, 3));
}

static void TestMoveJumpRules(void) {
    olyGate_t pads[5], plats[3];
    float p[3], v[3], land[2], top = 2264;
    int k;

    // circle jump: on the ground behind the line within 8 m of movement, then one jump
    assert(OLY_CircleJumpStep(0, -64, qtrue, qtrue, 0) == OLY_CJ_ON);
    assert(OLY_CircleJumpStep(200, -10, qtrue, qtrue, 0) == OLY_CJ_ON);
    assert(OLY_CircleJumpStep(200, -10, qfalse, qtrue, 270) == OLY_CJ_JUMP);
    assert(OLY_CircleJumpStep(200, 5, qfalse, qtrue, 270) == OLY_CJ_JUMP);  // took off behind, over it this frame
    assert(OLY_CircleJumpStep(100, 0, qtrue, qtrue, 0) == OLY_CJ_STEPPED);
    assert(OLY_CircleJumpStep(100, 30, qtrue, qtrue, 0) == OLY_CJ_STEPPED);
    assert(OLY_CircleJumpStep(OLY_CJ_RUNUP + 1, -10, qtrue, qtrue, 0) == OLY_CJ_LONG);  // circling for speed
    assert(OLY_CircleJumpStep(OLY_CJ_RUNUP + 1, -10, qfalse, qtrue, 270) == OLY_CJ_LONG);
    assert(OLY_CircleJumpStep(100, -10, qfalse, qtrue, 0) == OLY_CJ_NOJUMP);  // walked off something
    assert(OLY_CircleJumpStep(100, -10, qfalse, qfalse, 200) == OLY_CJ_NOJUMP);

    // ramp jump: the run-up, then the flight past the edge, from the ramp
    assert(OLY_RampStep(-900, qtrue, 0, qfalse) == OLY_RAMP_ON);
    assert(OLY_RampStep(-600, qfalse, 0, qfalse) == OLY_RAMP_ON);     // a hop on the runway
    assert(OLY_RampStep(-100, qtrue, 150, qfalse) == OLY_RAMP_ON);    // up the ramp
    assert(OLY_RampStep(10, qtrue, 192, qfalse) == OLY_RAMP_ON);      // on the edge's lip
    assert(OLY_RampStep(5, qfalse, 190, qfalse) == OLY_RAMP_JUMP);
    assert(OLY_RampStep(5, qfalse, OLY_RAMP_MIN_RISE, qfalse) == OLY_RAMP_JUMP);  // a jump low on the ramp
    assert(OLY_RampStep(5, qfalse, 0, qfalse) == OLY_RAMP_NOTRAMP);   // jumped over the ramp from the runway
    assert(OLY_RampStep(5, qfalse, 190, qtrue) == OLY_RAMP_WIDE);
    assert(OLY_RampStep(50, qtrue, 0, qfalse) == OLY_RAMP_AROUND);    // walked round it into the pit
    assert(OLY_RampStep(50, qtrue, 0, qtrue) == OLY_RAMP_WIDE);

    // trampolines: 5 pads 640 apart, half side 64; which pad, in order
    for (k = 0; k < 5; k++) {
        memset(&pads[k], 0, sizeof(pads[k]));
        pads[k].origin[0] = 704, pads[k].origin[1] = 7616 + 640 * k, pads[k].origin[2] = 24;
        pads[k].width = 64;
    }
    p[0] = 704 + 100, p[1] = 8256 - 30, p[2] = 40;
    assert(OLY_PadUnder(pads, 5, p, 48) == 1);
    p[0] = 704 + 113;
    assert(OLY_PadUnder(pads, 5, p, 48) == -1);
    p[0] = 704, p[1] = 7616 + 640 * 4 + 64;
    assert(OLY_PadUnder(pads, 5, p, 48) == 4);
    assert(OLY_PadStep(0, 0) == 1 && OLY_PadStep(2, 2) == 1);
    assert(OLY_PadStep(3, 2) == -1 && OLY_PadStep(4, 1) == -1);   // skipped
    assert(OLY_PadStep(1, 2) == 0 && OLY_PadStep(-1, 2) == 0);    // one already used, or none
    // the target: 10 in the middle metre, one less each metre out, none past 10 m
    assert(OLY_TrampolinePoints(0) == 10000 && OLY_TrampolinePoints(31.9f) == 10000);
    assert(OLY_TrampolinePoints(32) == 9000 && OLY_TrampolinePoints(100) == 7000);
    assert(OLY_TrampolinePoints(319) == 1000 && OLY_TrampolinePoints(320) == 0);
    assert(OLY_TrampolinePoints(-5) == 10000 && OLY_TrampolinePoints(5000) == 0);

    // controlled fall (O-59): 3 domes 250 apart, each smaller; a gate is the
    // standing point on a dome's top, its radius the width
    for (k = 0; k < 3; k++) {
        memset(&plats[k], 0, sizeof(plats[k]));
        plats[k].origin[0] = 0, plats[k].origin[1] = 400 * (k + 1), plats[k].origin[2] = top - 250 * (k + 1);
        plats[k].width = 128 - 32 * k;
    }
    p[0] = 0, p[1] = 0, p[2] = top;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_SAME);    // a hop on the top
    p[0] = 0, p[1] = 400, p[2] = top - 250;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_NEXT);    // on its top
    assert(OLY_DropLanding(plats, 3, 1, p, top) == OLY_DROP_SAME);
    p[0] = 100, p[1] = 400 + 30, p[2] = top - 250 - 40;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_NEXT);    // low on its cap, the box past its rim
    p[0] = 110, p[1] = 400 + 100;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_MISSED);  // beside it (round: past the corner)
    p[0] = 100, p[1] = 400 + 30, p[2] = top - 250 - 130;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_MISSED);  // below its sides
    p[2] = top - 250 + 3;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_MISSED);  // above its top
    p[0] = 0, p[1] = 800, p[2] = top - 500;
    assert(OLY_DropLanding(plats, 3, 0, p, top) == OLY_DROP_MISSED);  // one skipped
    assert(OLY_DropLanding(plats, 3, 1, p, top) == OLY_DROP_NEXT);
    p[1] = 1200, p[2] = top - 750;
    assert(OLY_DropLanding(plats, 3, 2, p, top) == OLY_DROP_NEXT);
    assert(OLY_DropLanding(plats, 3, 3, p, top) == OLY_DROP_SAME);    // on the bottom one
    p[2] = -8;
    assert(OLY_DropLanding(plats, 3, 3, p, top) == OLY_DROP_MISSED);  // the ground
    // the drop's numbers (jumps.py, jumpsim.c drop): a walk off the top
    // (DR_TOP_FALL, 224 u) lands under PM_CrashLand's first damage (delta 42
    // of v^2 / 10000), a jump off it (270 up) over it; a run off a cap's rim
    // falls DR_FALL (208) to the next top, plus the slope's downward speed
    // (37.5 degrees at 320 u/s): under it with a little to spare, so a
    // landing further down the cap can hurt
    assert(2 * 800 * 224 * 0.0001f < 42 && 2 * 800 * (224 + 270.0f * 270 / 1600) * 0.0001f > 42);
    assert((195.0f * 195 + 2 * 800 * 208) * 0.0001f < 42 && (195.0f * 195 + 2 * 800 * (208 + 32)) * 0.0001f > 42);
    assert(2 * 800 * 448 * 0.0001f > 62);  // EV_FALL_FAR, the full 10 of damage

    // where a fall comes down: across from 256 up, and a pad's throw
    p[0] = 0, p[1] = 0, p[2] = 280, v[0] = 400, v[1] = 0, v[2] = 0;
    assert(OLY_LandingPoint(p, v, 24, 800, land) && fabsf(land[0] - 320) < 0.5f && fabsf(land[1]) < 0.01f);
    v[2] = 640, p[2] = 24;  // a pad's throw: up 0.8 s and down again
    assert(OLY_LandingPoint(p, v, 24, 800, land) && fabsf(land[0] - 640) < 0.5f);
    p[2] = 0, v[2] = 0;
    assert(!OLY_LandingPoint(p, v, 24, 800, land));  // below it already, going nowhere up
}

// O-35: the skip of a test migration, the plasma climb's keys
static qboolean SkipPlasmaKey(const char *key) {
    return !strncmp(key, "pctime@", 7);
}


// O-53: flagged marks are saved and ranked; an admin clears them (ok) or
// sets them aside (reject), which moves them to the player's file's
// rejected list, off the board, and back (restore). Nothing is deleted.
static int rejectedSeen;

static void CountRejected(int n, const char *key, const olyRecord_t *rec, void *ctx) {
    (void)key;
    (void)ctx;
    rejectedSeen = n;
    CHECK("rejected row", rec->score > 0 && rec->name[0]);
}

static void TestReview(void) {
    static const char *K = "strafe@oly_stadium~0a0b0c0d#r1-cpm-0badc0de";
    const uint64_t D = 76561198000000011ull, E = 76561198000000012ull, F = 76561198000000013ull;
    const olyRecord_t *recs;
    olyRecord_t rec;
    char text[8192];
    int pos, score;

    // a flagged mark: saved, ranked first, flags on the board and in the file
    CHECK("review flagged saved", OLYR_SubmitFlagged(OLY_POOL_VERIFIED, D, "Delta", K, 40000,
                                                     OLYF_SPEED_OVER_BAND | OLYF_LAG_BURST, &pos) ==
                                      (OLYR_NEW_PB | OLYR_NEW_RECORD) && pos == 0);
    CHECK("review clean saved", OLYR_SubmitFlagged(OLY_POOL_VERIFIED, E, "Echo", K, 30000, 0, &pos) == OLYR_NEW_PB &&
                                    pos == 1);
    CHECK("review third", OLYR_SubmitFlagged(OLY_POOL_VERIFIED, F, "Foxtrot", K, 20000, OLYF_TEST, &pos) == OLYR_NEW_PB &&
                              pos == 2);
    CHECK("review board flags", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 &&
                                    recs[0].flags == (OLYF_SPEED_OVER_BAND | OLYF_LAG_BURST) && recs[1].flags == 0);
    CHECK("review file flags", ReadFile("olympics/players/76561198000000011.json", text, sizeof(text)) > 0 &&
                                   strstr(text, "\"speed_over_band\"") && strstr(text, "\"lag_burst\""));
    // flags survive a map start (the boards come from the files)
    OLYR_Init();
    CHECK("review flags reloaded", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 &&
                                       recs[0].flags == (OLYF_SPEED_OVER_BAND | OLYF_LAG_BURST) && recs[2].flags == OLYF_TEST);
    // the replay's verdict comes later: only on the same mark
    CHECK("review add flags", OLYR_AddFlags(OLY_POOL_VERIFIED, E, K, 30000, OLYF_RESIM_MISMATCH) &&
                                  OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 && recs[1].flags == OLYF_RESIM_MISMATCH);
    CHECK("review add flags, other mark", !OLYR_AddFlags(OLY_POOL_VERIFIED, E, K, 31000, OLYF_TEST));
    // ok: the review flags go, who made it stays
    OLYR_AddFlags(OLY_POOL_VERIFIED, D, K, 40000, OLYF_UNVERIFIED);
    CHECK("review ok", OLYR_ReviewOk(OLY_POOL_VERIFIED, K, 1, &rec) && rec.steamId == D &&
                           OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 && recs[0].flags == OLYF_UNVERIFIED);
    CHECK("review ok, no such rank", !OLYR_ReviewOk(OLY_POOL_VERIFIED, K, 4, &rec) &&
                                         !OLYR_ReviewOk(OLY_POOL_VERIFIED, K, 0, &rec));
    OLYR_Init();
    CHECK("review ok kept", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 && !(recs[0].flags & OLYF_REVIEW));
    // reject: off the board, the next ones move up, the mark is in the file's rejected list
    CHECK("review reject", OLYR_Reject(OLY_POOL_VERIFIED, K, 1, &rec) && rec.steamId == D && rec.score == 40000);
    CHECK("review rejected off the board", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 2 && recs[0].steamId == E &&
                                               recs[1].steamId == F);
    CHECK("review rejected, no PB", !OLYR_PersonalBest(OLY_POOL_VERIFIED, D, K, &score));
    CHECK("review rejected in the file", ReadFile("olympics/players/76561198000000011.json", text, sizeof(text)) > 0 &&
                                             strstr(text, "\"rejected\"") && strstr(text, "40000"));
    rejectedSeen = 0;
    CHECK("review list rejected", OLYR_ListRejected(OLY_POOL_VERIFIED, K, CountRejected, NULL) == 1 && rejectedSeen == 1);
    CHECK("review list rejected, other key", OLYR_ListRejected(OLY_POOL_VERIFIED, LJ, NULL, NULL) == 0);
    OLYR_Init();
    CHECK("review rejected stays off", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 2 && recs[0].steamId == E);
    // a new mark from the same player while the old one is set aside
    CHECK("review new PB", OLYR_SubmitFlagged(OLY_POOL_VERIFIED, D, "Delta", K, 25000, 0, &pos) == OLYR_NEW_PB &&
                               pos == 1);
    // restore: the set-aside mark beats it, so it comes back (and to the top)
    CHECK("review restore", OLYR_Restore(OLY_POOL_VERIFIED, K, 1, &rec) == 1 && rec.score == 40000);
    CHECK("review restored", OLYR_Board(OLY_POOL_VERIFIED, K, &recs) == 3 && recs[0].steamId == D &&
                                 recs[0].score == 40000 && OLYR_PersonalBest(OLY_POOL_VERIFIED, D, K, &score) &&
                                 score == 40000);
    CHECK("review nothing left to restore", OLYR_Restore(OLY_POOL_VERIFIED, K, 1, &rec) == 0 &&
                                                OLYR_ListRejected(OLY_POOL_VERIFIED, K, NULL, NULL) == 0);
    // a mark set aside that the player has since beaten stays set aside
    CHECK("review reject F", OLYR_Reject(OLY_POOL_VERIFIED, K, 3, &rec) && rec.steamId == F);
    CHECK("review F better", OLYR_SubmitFlagged(OLY_POOL_VERIFIED, F, "Foxtrot", K, 35000, 0, &pos) == OLYR_NEW_PB);
    CHECK("review restore beaten", OLYR_Restore(OLY_POOL_VERIFIED, K, 1, &rec) == -1 &&
                                       OLYR_ListRejected(OLY_POOL_VERIFIED, K, NULL, NULL) == 1);
}

int main(void) {
    const uint64_t A = 76561198000000001ull, B = 76561198000000002ull, C = 76561198000000003ull;
    char text[8192];
    int score, gold, silver, bronze, i;

    snprintf(root, sizeof(root), "%s/olympics-records-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    assert(mkdtemp(root));

    TestMarkRules();
    TestCourseEvents();  // O-29
    OLYR_Init();  // empty directory: no boards

    // first mark: personal best and server record
    assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LJ, 15000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    // a worse mark changes nothing
    assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LJ, 14000) == 0);
    // a better one is both again
    assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LJ, 16000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    // B below A: personal best only
    assert(OLYR_Submit(OLY_POOL_VERIFIED, B, "Bravo", LJ, 15500) == OLYR_NEW_PB);
    {
        uint64_t ids[] = {A, B};
        int scores[] = {16000, 15500};
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 2, ids, scores);
    }
    // B takes the record; A keeps one row
    assert(OLYR_Submit(OLY_POOL_VERIFIED, B, "Bravo", LJ, 16500) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    {
        uint64_t ids[] = {B, A};
        int scores[] = {16500, 16000};
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 2, ids, scores);
    }
    // a tie keeps the older mark ahead
    assert(OLYR_Submit(OLY_POOL_VERIFIED, C, "Charlie", LJ, 16500) == OLYR_NEW_PB);
    {
        uint64_t ids[] = {B, C, A};
        int scores[] = {16500, 16500, 16000};
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, ids, scores);
    }

    // lower is better for lap times
    assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LAP, 30000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LAP, 31000) == 0);
    assert(OLYR_Submit(OLY_POOL_VERIFIED, B, "Bravo", LAP, 29000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    {
        uint64_t ids[] = {B, A};
        int scores[] = {29000, 30000};
        ExpectBoard(OLY_POOL_VERIFIED, LAP, 2, ids, scores);
    }

    // unverified marks stay in their own pool
    assert(OLYR_Submit(OLY_POOL_UNVERIFIED, C, "Charlie", LJ, 99000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
    {
        uint64_t ids[] = {B, C, A};
        int scores[] = {16500, 16500, 16000};
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, ids, scores);
    }
    assert(OLYR_PersonalBest(OLY_POOL_VERIFIED, C, LJ, &score) && score == 16500);
    assert(OLYR_PersonalBest(OLY_POOL_UNVERIFIED, C, LJ, &score) && score == 99000);
    assert(ReadFile("olympics/unverified/players/76561198000000003.json", text, sizeof(text)) > 0);

    // round results: attempts add up, medals count
    OLYR_RoundResult(OLY_POOL_VERIFIED, A, "Alpha", LJ, 7, OLY_MEDAL_GOLD);
    OLYR_RoundResult(OLY_POOL_VERIFIED, A, "Alpha", LJ, 3, OLY_MEDAL_SILVER);
    OLYR_RoundResult(OLY_POOL_VERIFIED, A, "Alpha", LJ, 1, OLY_MEDAL_NONE);
    OLYR_Medals(OLY_POOL_VERIFIED, A, &gold, &silver, &bronze);
    assert(gold == 1 && silver == 1 && bronze == 0);
    assert(ReadFile("olympics/players/76561198000000001.json", text, sizeof(text)) > 0);
    assert(strstr(text, "\"attempts\" : 11"));
    assert(strstr(text, "\"steamId\" : \"76561198000000001\""));
    // no file and no medal: nothing written
    OLYR_RoundResult(OLY_POOL_VERIFIED, 43, "Nobody", LJ, 5, OLY_MEDAL_NONE);
    assert(ReadFile("olympics/players/43.json", text, sizeof(text)) < 0);
    // no file but a medal (events without records): the file is created
    OLYR_RoundResult(OLY_POOL_VERIFIED, 42, "Medal", LJ, 5, OLY_MEDAL_GOLD);
    OLYR_Medals(OLY_POOL_VERIFIED, 42, &gold, &silver, &bronze);
    assert(gold == 1 && silver == 0 && bronze == 0);
    // O-50: the medal table follows the round results: A (1 gold, 1 silver) ahead of 42 (1 gold)
    {
        const olyMedalRow_t *rows;
        olyStats_t st;

        assert(OLYR_MedalTable(OLY_POOL_VERIFIED, &rows) == 2);
        assert(rows[0].steamId == A && rows[0].gold == 1 && rows[0].silver == 1 && !strcmp(rows[0].name, "Alpha"));
        assert(rows[1].steamId == 42 && rows[1].gold == 1 && rows[1].silver == 0);
        assert(OLYR_MedalTable(OLY_POOL_GUID, &rows) == 0);
        assert(OLYR_MedalTable((olyPool_t)-1, &rows) == 0 && !rows);
        assert(OLYR_MedalTable(OLY_NUM_POOLS, &rows) == 0 && !rows);
        // a player's totals: medals, marks saved and the attempts in them
        assert(OLYR_Stats(OLY_POOL_VERIFIED, A, &st));
        assert(st.gold == 1 && st.silver == 1 && st.bronze == 0 && st.marks == 2 && st.attempts == 11);
        assert(!OLYR_Stats(OLY_POOL_VERIFIED, 43, &st) && st.gold == 0 && st.marks == 0);
        assert(!OLYR_Stats(OLY_POOL_VERIFIED, 0, &st));
    }

    // awkward names survive the round trip
    assert(OLYR_Submit(OLY_POOL_VERIFIED, C, "Ch\"ar\\lie^1x", LAP, 28000) ==
           (OLYR_NEW_PB | OLYR_NEW_RECORD));

    // a fresh map start rebuilds the boards from the files alone
    OLYR_Init();
    {
        uint64_t ids[] = {B, C, A};
        int scores[] = {16500, 16500, 16000};
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, ids, scores);
    }
    {
        const olyRecord_t *recs;
        assert(OLYR_Board(OLY_POOL_VERIFIED, LAP, &recs) == 3);
        assert(recs[0].steamId == C && !strcmp(recs[0].name, "Ch\"ar\\lie^1x"));
    }
    // O-50: the medal table rebuilt from the files alone; then twelve more
    // medallists: it keeps the best OLYR_MEDAL_TOP, and a player outside it
    // gets in when their medals beat the last row
    {
        const olyMedalRow_t *rows;
        uint64_t id;
        int n;

        assert(OLYR_MedalTable(OLY_POOL_VERIFIED, &rows) == 2 && rows[0].steamId == A && rows[1].steamId == 42);
        for (id = 1000; id < 1012; id++) {
            OLYR_RoundResult(OLY_POOL_VERIFIED, id, "Bronzer", LJ, 1, OLY_MEDAL_BRONZE);
        }
        n = OLYR_MedalTable(OLY_POOL_VERIFIED, &rows);
        assert(n == OLYR_MEDAL_TOP && rows[0].steamId == A && rows[1].steamId == 42);
        assert(rows[2].steamId == 1000 && rows[n - 1].steamId == 1007);  // ties: the earlier stays ahead
        OLYR_RoundResult(OLY_POOL_VERIFIED, 1011, "Bronzer", LJ, 1, OLY_MEDAL_SILVER);  // was out of the table
        n = OLYR_MedalTable(OLY_POOL_VERIFIED, &rows);
        assert(n == OLYR_MEDAL_TOP && rows[2].steamId == 1011 && rows[2].silver == 1 && rows[2].bronze == 1);
        OLYR_RoundResult(OLY_POOL_VERIFIED, 42, "Medal", LJ, 1, OLY_MEDAL_GOLD);  // 42 goes first, one row
        n = OLYR_MedalTable(OLY_POOL_VERIFIED, &rows);
        assert(n == OLYR_MEDAL_TOP && rows[0].steamId == 42 && rows[0].gold == 2 && rows[1].steamId == A);
        for (i = 1; i < n; i++) {
            assert(rows[i].steamId != 42);
        }
        OLYR_Init();
        n = OLYR_MedalTable(OLY_POOL_VERIFIED, &rows);
        assert(n == OLYR_MEDAL_TOP && rows[0].steamId == 42 && rows[1].steamId == A && rows[2].steamId == 1011);
    }
    {
        uint64_t ids[] = {C};
        int scores[] = {99000};
        ExpectBoard(OLY_POOL_UNVERIFIED, LJ, 1, ids, scores);
    }

    // players without Steam: their own directory, named by the guid id in hex,
    // so the same number as a Steam id never shares a file
    {
        const uint64_t G = 0x0123456789abcdefull;
        const uint64_t GD = 81985529216486895ull;  // the same number, as a Steam id would be
        const olyRecord_t *recs;

        CHECK("guid pb saved", OLYR_Submit(OLY_POOL_GUID, G, "Solo", LJ, 7420) & OLYR_NEW_PB);
        CHECK("guid file path", ReadFile("olympics/unverified/guid/0123456789abcdef.json", text, sizeof(text)) > 0);
        CHECK("guid file keeps the guid", strstr(text, "\"guid\" : \"0123456789abcdef\"") != NULL);
        CHECK("guid not in the Steam stores",
              ReadFile("olympics/unverified/players/81985529216486895.json", text, sizeof(text)) < 0 &&
              ReadFile("olympics/players/81985529216486895.json", text, sizeof(text)) < 0);
        CHECK("guid and Steam id apart", OLYR_Submit(OLY_POOL_UNVERIFIED, GD, "Steam", LJ, 1000) & OLYR_NEW_PB);
        CHECK("guid pb kept apart", OLYR_PersonalBest(OLY_POOL_GUID, G, LJ, &score) && score == 7420);
        CHECK("steam pb kept apart", OLYR_PersonalBest(OLY_POOL_UNVERIFIED, GD, LJ, &score) && score == 1000);
        CHECK("guid pb improves", OLYR_Submit(OLY_POOL_GUID, G, "Solo", LJ, 7000) == 0 &&
                                      (OLYR_Submit(OLY_POOL_GUID, G, "Solo", LJ, 7600) & OLYR_NEW_PB));
        OLYR_Init();
        CHECK("guid pb back from the file", OLYR_PersonalBest(OLY_POOL_GUID, G, LJ, &score) && score == 7600);
        CHECK("guid board rebuilt", OLYR_Board(OLY_POOL_GUID, LJ, &recs) == 1 && recs[0].steamId == G);
        CHECK("verified board untouched", OLYR_Board(OLY_POOL_VERIFIED, LJ, &recs) == 3);
        lastPrint[0] = '\0';
        OLYR_PrintPersonalBests(&g_entities[0], OLY_POOL_GUID, G, "");
        CHECK("guid pb listed", strstr(lastPrint, "(no Steam id)") && strstr(lastPrint, LJ));
    }

    // the board keeps the best ten
    for (i = 0; i < 12; i++) {
        OLYR_Submit(OLY_POOL_VERIFIED, 1000 + i, va("P%d", i), "strafe@dm6#r1-1", 10000 + i * 100);
    }
    {
        const olyRecord_t *recs;
        assert(OLYR_Board(OLY_POOL_VERIFIED, "strafe@dm6#r1-1", &recs) == OLYR_TOP);
        assert(recs[0].steamId == 1011 && recs[0].score == 11100);
        assert(recs[OLYR_TOP - 1].steamId == 1002);
        assert(!strncmp(recs[0].date, "2026-12-26 16:", 14));
    }

    // personal bests listing reaches the player
    lastPrint[0] = '\0';
    OLYR_PrintPersonalBests(&g_entities[0], OLY_POOL_VERIFIED, A, "longjump");
    assert(strstr(lastPrint, "1 gold, 1 silver, 0 bronze"));
    assert(strstr(lastPrint, LJ) && !strstr(lastPrint, LAP));

    // a corrupt file is ignored, not fatal
    {
        char path[1024];
        FILE *fp;

        snprintf(path, sizeof(path), "%s/olympics/players/999.json", root);
        fp = fopen(path, "wb");
        fputs("{\"steamId\": \"999\", \"pb\": {\"x\": ", fp);
        fclose(fp);
        OLYR_Init();
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, (uint64_t[]){B, C, A}, (int[]){16500, 16500, 16000});

        // and never overwritten: a new mark for that player is not saved
        assert(OLYR_Submit(OLY_POOL_VERIFIED, 999, "Broken", LJ, 50000) == 0);
        assert(ReadFile("olympics/players/999.json", text, sizeof(text)) > 0);
        assert(!strcmp(text, "{\"steamId\": \"999\", \"pb\": {\"x\": "));
    }

    // a half-written main file is recovered from its backup copy
    {
        char path[1024];
        FILE *fp;

        snprintf(path, sizeof(path), "%s/olympics/players/76561198000000001.json", root);
        fp = fopen(path, "wb");
        fputs("{\"steamId\": \"7656", fp);
        fclose(fp);
        assert(OLYR_PersonalBest(OLY_POOL_VERIFIED, A, LJ, &score) && score == 16000);
        OLYR_Init();
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, (uint64_t[]){B, C, A}, (int[]){16500, 16500, 16000});
        // the next save rewrites both copies whole
        assert(OLYR_Submit(OLY_POOL_VERIFIED, A, "Alpha", LJ, 17000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
        assert(ReadFile("olympics/players/76561198000000001.json", text, sizeof(text)) > 0);
        assert(strstr(text, "\"score\" : 17000"));
    }

    // O-26: marks saved before O-26 (no physics in the key) are filed under the
    // physics they were made with when the server runs it; others stay
    {
        const char *pre = "olympics/players/76561198000000077.json";
        const olyRecord_t *recs;
        char path[1024];
        FILE *fp;

        snprintf(path, sizeof(path), "%s/%s", root, pre);
        fp = fopen(path, "wb");
        fputs("{\"steamId\": \"76561198000000077\", \"lastName\": \"Old\", \"pb\": {"
              "\"longjump@*#r1-0badf00d\": {\"score\": 7000, \"date\": \"2026-01-01 10:00:00\", \"attempts\": 4},"
              "\"longjump@*#r1-cpm-1234abcd\": {\"score\": 6500, \"date\": \"2026-12-27 10:00:00\", \"attempts\": 2},"
              "\"rjhigh@oly_stadium~0f0f0f0f#r2-0badf00d\": {\"score\": 300, \"date\": \"2026-01-02 10:00:00\", \"attempts\": 1},"
              "\"strafe@dm6#r1-aaaaaaaa\": {\"score\": 9000, \"date\": \"2026-01-03 10:00:00\", \"attempts\": 1}},"
              " \"medals\": {\"gold\": 2, \"silver\": 0, \"bronze\": 1}}", fp);
        fclose(fp);

        // a server on VQ3: the PQL marks are not its, they wait
        OLYR_SetMigration(NULL, NULL);
        OLYR_Init();
        CHECK("vq3 leaves old marks", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-0badf00d", &recs) == 1);
        CHECK("vq3 file untouched", ReadFile(pre, text, sizeof(text)) > 0 && strstr(text, "#r1-0badf00d"));

        // the server on CPM, the physics they were made with: filed under it
        OLYR_SetMigration("0badf00d", "cpm-1234abcd");
        OLYR_Init();
        CHECK("old key gone", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-0badf00d", &recs) == 0);
        CHECK("merged into cpm, the better mark",
              OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-cpm-1234abcd", &recs) == 1 && recs[0].score == 7000 &&
                  !strcmp(recs[0].date, "2026-01-01 10:00:00"));
        CHECK("station key filed",
              OLYR_Board(OLY_POOL_VERIFIED, "rjhigh@oly_stadium~0f0f0f0f#r2-cpm-1234abcd", &recs) == 1 &&
                  recs[0].score == 300);
        CHECK("other rules untouched", OLYR_Board(OLY_POOL_VERIFIED, "strafe@dm6#r1-aaaaaaaa", &recs) == 1);
        CHECK("never under vq3", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-vq3-1234abcd", &recs) == 0);
        CHECK("pb under cpm", OLYR_PersonalBest(OLY_POOL_VERIFIED, 76561198000000077ull, "longjump@*#r1-cpm-1234abcd",
                                                &score) && score == 7000);
        CHECK("file rewritten", ReadFile(pre, text, sizeof(text)) > 0 && !strstr(text, "-0badf00d") &&
                                    strstr(text, "\"longjump@*#r1-cpm-1234abcd\"") && strstr(text, "\"attempts\" : 6") &&
                                    strstr(text, "\"gold\" : 2") && strstr(text, "\"lastName\" : \"Old\""));
        CHECK("backup written", ReadFile("olympics/players/76561198000000077.bak", text, sizeof(text)) > 0 &&
                                    strstr(text, "cpm-1234abcd"));
        // the other players' marks are not touched
        ExpectBoard(OLY_POOL_VERIFIED, LJ, 3, (uint64_t[]){A, B, C}, (int[]){17000, 16500, 16500});
        // a second start moves nothing more
        ReadFile(pre, text, sizeof(text));
        {
            char again[8192];

            OLYR_Init();
            CHECK("migrated once", ReadFile(pre, again, sizeof(again)) > 0 && !strcmp(text, again));
        }
        // the mark from before is a CPM mark now: a CPM mark has to beat it
        CHECK("cpm mark below the old one",
              OLYR_Submit(OLY_POOL_VERIFIED, 76561198000000077ull, "Old", "longjump@*#r1-cpm-1234abcd", 6900) == 0);
        CHECK("vq3 marks apart", OLYR_Submit(OLY_POOL_VERIFIED, 76561198000000077ull, "Old",
                                             "longjump@*#r1-vq3-1234abcd", 5000) == (OLYR_NEW_PB | OLYR_NEW_RECORD));
        OLYR_SetMigration(NULL, NULL);
    }

    // O-35: marks saved from O-26 to O-35 (the plasma gun and the grenade
    // were not in the rules) get the new rules, but the plasma and grenade
    // events' only when the factory's weapons were the preset's
    {
        const char *f = "olympics/players/76561198000000078.json";
        const olyRecord_t *recs;
        char path[1024];
        FILE *fp;

        snprintf(path, sizeof(path), "%s/%s", root, f);
        MakeDirs(path);
        fp = fopen(path, "wb");
        fputs("{\"steamId\": \"76561198000000078\", \"lastName\": \"Mid\", \"pb\": {"
              "\"longjump@*#r1-vq3-11112222\": {\"score\": 6000, \"date\": \"2026-12-28 10:00:00\", \"attempts\": 2},"
              "\"pctime@oly_stadium~0e0e0e0e#r1-vq3-11112222\": {\"score\": 40000, \"date\": \"2026-12-28 10:01:00\", \"attempts\": 1},"
              "\"longjump@*#r1-cpm-11112222\": {\"score\": 6100, \"date\": \"2026-12-28 10:02:00\", \"attempts\": 1},"
              "\"strafe@*#r1-0badf00d\": {\"score\": 9000, \"date\": \"2026-01-03 10:00:00\", \"attempts\": 1}},"
              " \"medals\": {\"gold\": 0, \"silver\": 0, \"bronze\": 0}}", fp);
        fclose(fp);

        // a VQ3 server whose factory's plasma gun is not the preset's: no
        // pre-O-26 migration (those are cpm), the O-35 one skips plasma events
        OLYR_SetMigration(NULL, NULL);
        OLYR_AddMigration("vq3-11112222", "vq3-33334444", "O-35", SkipPlasmaKey);
        OLYR_Init();
        CHECK("O-35 mark moved", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-vq3-33334444", &recs) == 1 &&
                                     recs[0].score == 6000 && !strcmp(recs[0].date, "2026-12-28 10:00:00"));
        CHECK("O-35 old key gone", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-vq3-11112222", &recs) == 0);
        CHECK("plasma mark left", OLYR_Board(OLY_POOL_VERIFIED, "pctime@oly_stadium~0e0e0e0e#r1-vq3-11112222", &recs) == 1 &&
                                      OLYR_Board(OLY_POOL_VERIFIED, "pctime@oly_stadium~0e0e0e0e#r1-vq3-33334444", &recs) == 0);
        CHECK("other physics left", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-cpm-11112222", &recs) == 1);
        CHECK("pre-O-26 left", OLYR_Board(OLY_POOL_VERIFIED, "strafe@*#r1-0badf00d", &recs) == 1);
        CHECK("O-35 file rewritten", ReadFile(f, text, sizeof(text)) > 0 && strstr(text, "\"longjump@*#r1-vq3-33334444\"") &&
                                         strstr(text, "\"pctime@oly_stadium~0e0e0e0e#r1-vq3-11112222\""));

        // a CPM server with the race factory: both migrations, every event
        OLYR_SetMigration("0badf00d", "cpm-55556666");
        OLYR_AddMigration("cpm-11112222", "cpm-55556666", "O-35", NULL);
        OLYR_AddMigration("cpm-77778888", "cpm-55556666", "O-35", NULL);  // a third is not kept
        OLYR_Init();
        CHECK("O-35 cpm moved", OLYR_Board(OLY_POOL_VERIFIED, "longjump@*#r1-cpm-55556666", &recs) == 1 &&
                                    recs[0].score == 6100);
        CHECK("pre-O-26 straight to the new rules", OLYR_Board(OLY_POOL_VERIFIED, "strafe@*#r1-cpm-55556666", &recs) == 1);
        CHECK("vq3 keys left on cpm", OLYR_Board(OLY_POOL_VERIFIED, "pctime@oly_stadium~0e0e0e0e#r1-vq3-11112222", &recs) == 1);
        // the same rules or none: nothing to do
        OLYR_SetMigration(NULL, NULL);
        OLYR_AddMigration("cpm-55556666", "cpm-55556666", "O-35", NULL);
        OLYR_AddMigration("", "cpm-55556666", "O-35", NULL);
        ReadFile(f, text, sizeof(text));
        {
            char again[8192];

            OLYR_Init();
            CHECK("O-35 nothing more", ReadFile(f, again, sizeof(again)) > 0 && !strcmp(text, again));
        }
        OLYR_SetMigration(NULL, NULL);
    }

    // stations: placed, saved and loaded back; incomplete ones are not playable
    {
        olyStation_t *st;
        const olyStation_t *got;
        char h1[16], h2[16];
        FILE *fp;

        OLYS_Load();  // no file yet
        assert(OLYS_Count() == 0 && !OLYS_Dirty());
        st = OLYS_Edit("longjump", qtrue);
        st->start = (olyPoint_t){qtrue, {100, -200, 24}, 90};
        assert(OLYS_Get("longjump") && !OLYS_Get("longjump")->mark.set);  // callers check the second point
        st->mark = (olyPoint_t){qtrue, {100, 300, 24}, 90};
        st->width = 96;
        st = OLYS_Edit("strafejump", qtrue);
        st->start = (olyPoint_t){qtrue, {-50.5f, 0, 0}, 45};
        assert(OLYS_Dirty());
        OLYS_Hash(OLYS_Get("longjump"), h1, sizeof(h1));
        assert(OLYS_Save() && !OLYS_Dirty());
        assert(ReadFile("olympics/maps/olytest.json", text, sizeof(text)) > 0);

        OLYS_Load();
        assert(OLYS_Count() == 2 && !OLYS_Dirty());
        got = OLYS_Get("longjump");
        assert(got && got->width == 96 && got->mark.origin[1] == 300 && got->start.yaw == 90);
        OLYS_Hash(got, h2, sizeof(h2));
        assert(!strcmp(h1, h2));
        st = OLYS_Edit("strafejump", qfalse);
        assert(st && st->start.set && !st->mark.set && st->start.origin[0] == -50.5f);
        assert(!OLYS_Dirty());

        // moving a point gives the station a new id (and so new records)
        st = OLYS_Edit("longjump", qtrue);
        st->mark.origin[1] = 332;
        OLYS_Hash(st, h2, sizeof(h2));
        assert(strcmp(h1, h2));

        // O-24: the start area's depth is saved when set, and is part of the
        // id; a station without one keeps the id it had before O-24
        assert(OLYS_Get("longjump")->back == 0 && !strstr(text, "\"back\""));
        OLYS_Hash(st, h1, sizeof(h1));
        st->back = 64;
        OLYS_Hash(st, h2, sizeof(h2));
        assert(strcmp(h1, h2));
        assert(OLYS_Save());
        assert(ReadFile("olympics/maps/olytest.json", text, sizeof(text)) > 0 && strstr(text, "\"back\" : 64"));
        OLYS_Load();
        assert(OLYS_Get("longjump")->back == 64);
        OLYS_Hash(OLYS_Get("longjump"), h1, sizeof(h1));
        assert(!strcmp(h1, h2));

        assert(OLYS_Remove("strafejump") && !OLYS_Remove("strafejump") && OLYS_Count() == 1);
        assert(OLYS_Save());
        OLYS_Load();
        assert(OLYS_Count() == 1 && OLYS_Get("longjump")->mark.origin[1] == 332);

        // platform series come from the map's file and survive a save made in game
        snprintf(text, sizeof(text), "%s/olympics/maps/olytest.json", root);
        fp = fopen(text, "wb");
        fputs("{\"stations\": {\"platforms\": {\"start\": {\"x\": 1, \"y\": 2, \"z\": 3, \"yaw\": 0},"
              " \"series\": [{\"name\": \"yellow\", \"start\": {\"x\": 1, \"y\": 2, \"z\": 3, \"yaw\": 0},"
              " \"plats\": [[0, 0, -10, 64, 64, 0], [128, 0, -10, 192, 64, 0]]},"
              " {\"start\": {\"x\": 5, \"y\": 6, \"z\": 7, \"yaw\": 90}, \"plats\": [[1, 2, 3]]},"
              " {\"start\": {\"x\": 9, \"y\": 9, \"z\": 9, \"yaw\": 0}, \"plats\": [[0, 0, 0, 8, 8, 8]]}]},"
              " \"icefall\": {\"start\": {\"x\": -256, \"y\": 0, \"z\": -424, \"yaw\": 90}}}}", fp);
        fclose(fp);
        OLYS_Load();
        got = OLYS_Get("platforms");
        // the series with a malformed platform has none left, so it is dropped
        assert(got && got->numSeries == 2 && got->series[0].numPlats == 2 && got->series[1].start.origin[0] == 9);
        assert(got->series[0].maxs[1][0] == 192 && got->series[0].mins[1][2] == -10);
        assert(OLYS_Get("icefall") && !OLYS_Get("icefall")->mark.set);
        OLYS_Hash(got, h1, sizeof(h1));
        st = OLYS_Edit("icefall", qtrue);
        st->start.origin[0] = -250;
        assert(OLYS_Save());
        OLYS_Load();
        got = OLYS_Get("platforms");
        assert(got && got->numSeries == 2 && got->series[0].numPlats == 2 && got->series[0].maxs[1][0] == 192);
        assert(!strcmp(got->series[0].name, "yellow") && !got->series[1].name[0]);
        OLYS_Hash(got, h2, sizeof(h2));
        assert(!strcmp(h1, h2) && OLYS_Get("icefall")->start.origin[0] == -250);

        // O-28: gates, targets and spawns are read, saved and read back;
        // gates and targets are part of the id, spawns are not
        snprintf(text, sizeof(text), "%s/olympics/maps/olytest.json", root);
        fp = fopen(text, "wb");
        fputs("{\"stations\": {\"slalom\": {\"start\": {\"x\": 0, \"y\": 0, \"z\": 24, \"yaw\": 0},"
              " \"mark\": {\"x\": 2000, \"y\": 0, \"z\": 24, \"yaw\": 0}, \"width\": 128,"
              " \"gates\": [{\"x\": 500, \"y\": 64, \"z\": 24, \"yaw\": 0, \"width\": 48},"
              " {\"x\": 1000, \"y\": -64, \"z\": 24, \"yaw\": 0, \"width\": 48, \"height\": 96}, {\"x\": 3}],"
              " \"spawns\": [{\"x\": -100, \"y\": 0, \"z\": 24, \"yaw\": 0}, {\"x\": -100, \"y\": 64, \"z\": 24}]},"
              " \"flickrail\": {\"start\": {\"x\": 0, \"y\": 0, \"z\": 24, \"yaw\": 90},"
              " \"targets\": [{\"x\": 0, \"y\": 1000, \"z\": 64, \"size\": 24, \"delay\": 500, \"up\": 2000},"
              " {\"x\": 100, \"y\": 1000, \"z\": 64, \"shape\": \"box\", \"size\": 16, \"path\": [[300, 1000, 64],"
              " [300, 1200, 64]], \"speed\": 200}, {\"x\": 0, \"y\": 0, \"z\": 0, \"size\": 12, \"launch\": [0, 400, 600],"
              " \"model\": \"models/powerups/orb/r_orb.md3\"}, {\"x\": 1, \"size\": 0}]}}}", fp);
        fclose(fp);
        OLYS_Load();
        got = OLYS_Get("slalom");
        // a gate with no width gets the default one; a target with no size is dropped
        assert(got && got->numGates == 3 && got->gates[0].width == 48 && got->gates[1].height == 96 &&
               got->gates[0].height == OLY_GATE_HEIGHT && got->gates[2].width == 128);
        assert(got->numSpawns == 2 && got->spawns[1].origin[1] == 64 && got->spawns[0].set);
        got = OLYS_Get("flickrail");
        assert(got && got->numTargets == 3 && got->targets[0].delay == 500 && got->targets[0].up == 2000 &&
               got->targets[0].shape == OLY_SHAPE_SPHERE && got->targets[1].shape == OLY_SHAPE_BOX &&
               got->targets[1].numPath == 2 && got->targets[1].path[1][1] == 1200 && got->targets[1].speed == 200 &&
               got->targets[2].launched && got->targets[2].launch[2] == 600 && !got->targets[0].launched &&
               !strcmp(got->targets[2].model, "models/powerups/orb/r_orb.md3"));
        OLYS_Hash(OLYS_Get("slalom"), h1, sizeof(h1));
        OLYS_Hash(OLYS_Get("flickrail"), h2, sizeof(h2));
        assert(OLYS_Save());
        OLYS_Load();
        {
            char h3[16];

            OLYS_Hash(OLYS_Get("slalom"), h3, sizeof(h3));
            assert(!strcmp(h1, h3) && OLYS_Get("slalom")->numSpawns == 2 && OLYS_Get("slalom")->numGates == 3);
            OLYS_Hash(OLYS_Get("flickrail"), h3, sizeof(h3));
            assert(!strcmp(h2, h3) && OLYS_Get("flickrail")->targets[1].path[1][1] == 1200 &&
                   OLYS_Get("flickrail")->targets[2].launched);
            st = OLYS_Edit("slalom", qfalse);
            st->spawns[0].origin[0] = -300;  // spawns are not part of the id
            OLYS_Hash(st, h3, sizeof(h3));
            assert(!strcmp(h1, h3));
            st->gates[1].origin[1] = -96;  // gates are
            OLYS_Hash(st, h3, sizeof(h3));
            assert(strcmp(h1, h3));
            st->numGates = 0;  // and a station without gates hashes as before O-28
            OLYS_Hash(st, h1, sizeof(h1));
            st = OLYS_Edit("flickrail", qfalse);
            st->targets[0].size = 32;  // targets are
            OLYS_Hash(st, h3, sizeof(h3));
            assert(strcmp(h2, h3));
        }
        {
            olyStation_t plain;
            char h3[16];

            memset(&plain, 0, sizeof(plain));
            plain.start = OLYS_Get("slalom")->start;
            plain.mark = OLYS_Get("slalom")->mark;
            plain.width = OLYS_Get("slalom")->width;
            OLYS_Hash(&plain, h3, sizeof(h3));
            assert(!strcmp(h1, h3));
        }

        // a broken file is ignored, not half loaded
        snprintf(text, sizeof(text), "%s/olympics/maps/olytest.json", root);
        fp = fopen(text, "wb");
        fputs("{\"stations\": {\"longjump\": {\"start\": ", fp);
        fclose(fp);
        OLYS_Load();
        assert(OLYS_Count() == 0);
    }

    // O-16, O-18: the flags (landing flag and station markers) are flat quads
    // in the model's XZ plane, so at the run's yaw they are edge-on to a
    // player looking down the runway. They turn 90 degrees to face it.
    assert(OLY_FlagYaw(0.0f) == 90.0f);
    assert(OLY_FlagYaw(90.0f) == 180.0f);
    assert(OLY_FlagYaw(270.0f) == 0.0f);
    assert(fabsf(OLY_FlagYaw(300.0f) - 30.0f) < 0.01f);  // AngleNormalize360 keeps 16 bits
    assert(OLY_FlagYaw(-90.0f) == 0.0f);
    // the cgame draws them where the game put them (not spun as race
    // checkpoints), with the map's opaque flag shader when it has one
    assert(OLY_FLAG_GENERIC1 & OLY_FLAG_STATIC);
    assert(OLY_LANDMARK_GENERIC1 & OLY_FLAG_STATIC);
    assert(OLY_LANDMARK_GENERIC1 & OLY_FLAG_OPAQUE);
    assert(!(OLY_FLAG_GENERIC1 & OLY_FLAG_OPAQUE));
    // O-19: the station markers are opaque white, the landing flag red; a
    // separate bit, so an O-18 cgame keeps the stock look on the markers
    assert(OLY_FLAG_GENERIC1 & OLY_FLAG_WHITE);
    assert(!(OLY_LANDMARK_GENERIC1 & OLY_FLAG_WHITE));
    assert(!(OLY_FLAG_WHITE & (OLY_FLAG_NOPEDESTAL | OLY_FLAG_STATIC | OLY_FLAG_OPAQUE)));
    assert(OLY_FLAG_GENERIC1 <= 0xff && OLY_LANDMARK_GENERIC1 <= 0xff);  // generic1 is 8 bits on the wire

    // O-32, the aim events: their pure rules (g_oly_ev_aim.c)
    {
        float yaws[16], start[3] = {0, 0, 24}, p[3];
        int k, used = 0, prev = -1;

        // flick rail: 0.5 s a shot that hits nothing, 1 s a target let go, on a time
        assert(OLY_AimFlickPenalty(0, 0) == 0 && OLY_AimFlickPenalty(3, 0) == 1500);
        assert(OLY_AimFlickPenalty(2, 1) == 2000 && OLY_AimFlickPenalty(-1, -1) == 0);
        assert(OLY_PenaltyTime(14250, OLY_AimFlickPenalty(1, 1)) == 15750);
        // run and rail: 3 s a target still up at the finish (O-42: 18 targets,
        // 6 behind glass, the same 3 s each; a target left costs more than a
        // rail reload, so stopping or turning round to shoot one pays)
        assert(OLY_AimRunRailPenalty(0) == 0 && OLY_AimRunRailPenalty(8) == 24000);
        assert(OLY_AimRunRailPenalty(1) == 3000 && OLY_AimRunRailPenalty(18) == 54000);
        assert(OLY_AimRunRailPenalty(-1) == 0 && OLY_AIM_RUNRAIL_LEFT > 1500);
        // moving target: 10 points on the ball, none at 120 units, linear between
        assert(OLY_AimRocketPoints(0) == 10000 && OLY_AimRocketPoints(-5) == 10000);
        assert(OLY_AimRocketPoints(60) == 5000 && OLY_AimRocketPoints(12) == 9000);
        assert(OLY_AimRocketPoints(120) == 0 && OLY_AimRocketPoints(500) == 0);
        // lightning tracking: cells that hit out of those 10 s of fire make (one each 50 ms)
        assert(OLY_AimTrackShare(200, 10000, 50) == 100000);
        assert(OLY_AimTrackShare(150, 10000, 50) == 75000);
        assert(OLY_AimTrackShare(250, 10000, 50) == 100000);  // never above 100 %
        assert(OLY_AimTrackShare(0, 10000, 50) == 0 && OLY_AimTrackShare(10, 0, 50) == 0);
        // long rail: distance down the range, whatever the target's offset sideways
        p[0] = 160, p[1] = 768, p[2] = 50;
        assert(fabsf(OLY_AimRangeDist(start, 90, p) - 768) < 0.01f);
        p[0] = 300, p[1] = -40;
        assert(fabsf(OLY_AimRangeDist(start, 0, p) - 300) < 0.01f);
        assert(fabsf(OLY_AimYawTo(start, p) - (360 - 7.595f)) < 0.01f);
        p[0] = 0, p[1] = 100;
        assert(fabsf(OLY_AimYawTo(start, p) - 90) < 0.01f);
        // flick rail: 10 draws from the 16 places, never one twice, each at least
        // 40 degrees from the last while any such place is left
        for (k = 0; k < 16; k++) {
            yaws[k] = 90 - 75 + 10 * k;
        }
        for (k = 0; k < 10; k++) {
            int i = OLY_AimFlickNext(yaws, 16, used, prev, 40, (float)((k * 7919) % 100) / 100.0f);

            assert(i >= 0 && i < 16 && !(used & (1 << i)));
            assert(prev < 0 || fabsf(yaws[i] - yaws[prev]) >= 40);
            used |= 1 << i;
            prev = i;
        }
        // when nothing far enough is left, any place not used yet; -1 when all are used
        assert(OLY_AimFlickNext(yaws, 16, 0xffff & ~(1 << 5), 4, 40, 0.5f) == 5);
        assert(OLY_AimFlickNext(yaws, 16, 0xffff, 4, 40, 0.5f) == -1);
        assert(OLY_AimFlickNext(yaws, 16, 0, -1, 40, 0.999f) == 15 && OLY_AimFlickNext(yaws, 16, 0, -1, 40, 0) == 0);
    }

    // O-49: the moving targets take a new shape each round (OLY_TargetsVary):
    // the same seed (one round: every player, every heat) the same shape, two
    // seeds (two rounds) two shapes, every one inside the station's box and of
    // its difficulty. The paths and throws are the stadium's (range.py), its
    // spot at the origin, looking down +y.
    {
        static const float lg[6][3] = {{-320, 448, 50}, {320, 448, 50}, {96, 512, 110},
                                       {-256, 448, 80}, {224, 384, 40}, {-96, 448, 130}};
        static const float rm[4][3] = {{-576, 1024, 24}, {576, 1024, 24}, {192, 1152, 24}, {-320, 896, 24}};
        static const float ft[5][3] = {{-640, 512, 320}, {0, 768, 576}, {640, 512, 384},
                                       {320, 384, 640}, {-320, 384, 448}};
        static const struct {
            const char *name;
            const float (*p)[3];
            int n;
            float speed;
        } paths[] = {{"lgtrack", lg, 6, 300}, {"rocketmove", rm, 4, 256}, {"flyingtarget", ft, 5, 420}};
        float start[3] = {0, 0, 0}, spot[3] = {0, 0, 24};
        olyTargetDef_t base[24], out[24], again[24];
        int e, s, i, k;

        for (e = 0; e < (int)ARRAY_LEN(paths); e++) {
            float len0, turn0, leg0, lo[3], hi[3];
            int distinct = 0, kept = 0;
            float firsts[100][3];

            Com_Memset(base, 0, sizeof(base));
            VectorCopy(paths[e].p[0], base[0].origin);
            base[0].size = 14, base[0].up = 10000, base[0].speed = paths[e].speed;
            base[0].numPath = paths[e].n - 1;
            for (i = 1; i < paths[e].n; i++) {
                VectorCopy(paths[e].p[i], base[0].path[i - 1]);
            }
            for (k = 0; k < 3; k++) {
                lo[k] = hi[k] = paths[e].p[0][k];
                for (i = 1; i < paths[e].n; i++) {
                    lo[k] = paths[e].p[i][k] < lo[k] ? paths[e].p[i][k] : lo[k];
                    hi[k] = paths[e].p[i][k] > hi[k] ? paths[e].p[i][k] : hi[k];
                }
            }
            OLY_PathMetrics(base[0].origin, (const float (*)[3])base[0].path, base[0].numPath, &len0, &turn0, &leg0);
            // seed 0: the station's own path
            OLY_TargetsVary(base, out, 1, start, 90, 0);
            assert(!memcmp(&base[0], &out[0], sizeof(out[0])));
            for (s = 1; s <= 100; s++) {
                unsigned seed = OLY_SeedFor(0x49u, (unsigned)s);
                float len, turn, leg, a[3], b[3];
                int t;

                OLY_TargetsVary(base, out, 1, start, 90, seed);
                // the same round: another player (or a heat) gets the very same path
                OLY_TargetsVary(base, again, 1, start, 90, seed);
                assert(!memcmp(&out[0], &again[0], sizeof(out[0])));
                for (t = 0; t <= 30000; t += 137) {
                    OLY_PathPos(out[0].origin, (const float (*)[3])out[0].path, out[0].numPath, out[0].speed, t, a);
                    OLY_PathPos(again[0].origin, (const float (*)[3])again[0].path, again[0].numPath, again[0].speed,
                                t, b);
                    assert(VectorCompare(a, b));
                }
                // the same difficulty: corners, speed, lap length and turning in their band
                assert(out[0].numPath == base[0].numPath && out[0].speed == base[0].speed);
                assert(out[0].up == base[0].up && out[0].size == base[0].size && !out[0].launched);
                OLY_PathMetrics(out[0].origin, (const float (*)[3])out[0].path, out[0].numPath, &len, &turn, &leg);
                assert(fabsf(len - len0) <= 0.03f * len0 + 0.01f);
                assert(fabsf(turn - turn0) <= 0.20f * turn0 + 0.01f);
                assert(leg >= 0.4f * len0 / paths[e].n - 0.01f);
                // ... inside the box the station's path spans (in the venue)
                for (i = 0; i <= out[0].numPath; i++) {
                    const float *q = i ? out[0].path[i - 1] : out[0].origin;

                    for (k = 0; k < 3; k++) {
                        assert(q[k] >= lo[k] - 0.01f && q[k] <= hi[k] + 0.01f);
                    }
                }
                kept += !memcmp(&out[0], &base[0], sizeof(out[0]));
                VectorCopy(out[0].origin, firsts[s - 1]);
                for (i = 0; i < s - 1 && !VectorCompare(firsts[i], firsts[s - 1]); i++) {
                }
                distinct += i == s - 1;
            }
            // another round, another path: 100 seeds, 100 paths, none the station's
            printf("O-49 %s: %d distinct paths of 100, lap %.0f\n", paths[e].name, distinct, len0);
            assert(distinct == 100 && kept == 0);
        }

        // skeet: the 20 throws dealt anew, each at its own time, as many from each house
        Com_Memset(base, 0, sizeof(base));
        for (i = 0; i < 20; i++) {
            int side = i % 2 == 0 ? -1 : 1;

            base[i].origin[0] = side * 608, base[i].origin[1] = 256, base[i].origin[2] = 112;
            base[i].launch[0] = -side * (380 + 40 * (i % 3));
            base[i].launch[1] = 120 + 60 * (i % 5);
            base[i].launch[2] = 520 + 40 * (i % 4);
            base[i].launched = qtrue;
            base[i].delay = i * 2500, base[i].size = 14, base[i].up = 1500 + i;  // up: tells the throws apart
        }
        OLY_TargetsVary(base, out, 20, spot, 90, 0);
        assert(!memcmp(base, out, sizeof(out[0]) * 20));
        for (s = 1; s <= 100; s++) {
            unsigned seed = OLY_SeedFor(0x5ce7u, (unsigned)s);
            int used[20] = {0}, left = 0, moved = 0;

            OLY_TargetsVary(base, out, 20, spot, 90, seed);
            OLY_TargetsVary(base, again, 20, spot, 90, seed);
            assert(!memcmp(out, again, sizeof(out[0]) * 20));
            for (i = 0; i < 20; i++) {
                int from = out[i].up - 1500;

                assert(from >= 0 && from < 20 && !used[from]);
                used[from] = 1;
                moved += from != i;
                assert(out[i].delay == base[i].delay && out[i].launched);
                // the throw itself, from one house or its mirror image, always outwards
                assert(fabsf(out[i].origin[0]) == 608 && out[i].origin[1] == 256 && out[i].origin[2] == 112);
                assert(fabsf(out[i].launch[0]) == fabsf(base[from].launch[0]));
                assert((out[i].origin[0] > 0) == (out[i].launch[0] < 0));
                assert(out[i].launch[1] == base[from].launch[1] && out[i].launch[2] == base[from].launch[2]);
                left += out[i].origin[0] < 0;
            }
            assert(left == 10 && moved > 0);
        }
        // a target that stands still (flick rail's) stays where it is
        Com_Memset(base, 0, sizeof(base));
        base[0].origin[1] = 512, base[0].size = 14, base[0].up = 3000;
        OLY_TargetsVary(base, out, 1, spot, 90, 12345);
        assert(!memcmp(base, out, sizeof(out[0])));
        // the generator: the same seed, the same draws; floats in [0, 1)
        {
            unsigned a = 7, b = 7;

            for (i = 0; i < 1000; i++) {
                float f = OLY_RandFloat(&a);

                assert(f >= 0 && f < 1 && f == OLY_RandFloat(&b));
            }
            assert(OLY_SeedFor(1, 2) != OLY_SeedFor(1, 3) && OLY_SeedFor(1, 2) != OLY_SeedFor(2, 2));
        }
    }

    // O-34, targets: the proximity fuse and who sees a client's targets
    {
        float c0[3] = {0, 0, 0}, c1[3] = {0, 0, 0}, from[3], to[3], frac;

        // a rocket passing 10 units from a still sphere of 14 goes off on it; at 20 it does not
        from[0] = -100, from[1] = 10, from[2] = 0, to[0] = 100, to[1] = 10, to[2] = 0;
        CHECK("fuse near pass", OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        CHECK("fuse near pass frac", frac > 0.44f && frac < 0.48f);  // 100 - sqrt(14^2 - 10^2) = 90.2 of 200
        from[1] = to[1] = 20;
        CHECK("fuse wide pass", !OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        // short of it, or already past it, in this frame: no
        from[1] = to[1] = 0, to[0] = -30;
        CHECK("fuse short", !OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        from[0] = 30, to[0] = 100;
        CHECK("fuse past", !OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        // a moving target: the missile would miss where the target was and where
        // it is, but they cross (target 0 -> 200 on x, missile 100,-100 -> 100,100)
        from[0] = 100, from[1] = -100, to[0] = 100, to[1] = 100;
        c1[0] = 200;
        CHECK("fuse moving target", OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        CHECK("fuse moving target frac", frac > 0.4f && frac < 0.5f);
        // ... and running beside it, never closer than 50: no
        c1[0] = 0, from[0] = to[0] = 50, from[1] = -100, to[1] = 100;
        CHECK("fuse beside", !OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac));
        // a box target, and a missile still inside one
        from[0] = to[0] = 12, from[1] = -100, to[1] = 100;
        CHECK("fuse box", OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_BOX, 14, &frac));
        from[0] = to[0] = 15;
        CHECK("fuse box wide", !OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_BOX, 14, &frac));
        from[0] = from[1] = to[0] = to[1] = 5;
        CHECK("fuse inside", OLY_FuseHit(from, to, c0, c1, OLY_SHAPE_SPHERE, 14, &frac) && frac == 0);

        // visibility: anyone's targets are everyone's
        CHECK("vis anyone", OLY_TargetVis(-1, 16) == OLY_TVIS_ALL && OLY_TargetSeenBy(OLY_TVIS_ALL, -1, 3, 3, qtrue));
        // on up to 32 slots: the owner (3) and a spectator (5) following them;
        // not a free spectator (view 5), nor another player (view 4)
        CHECK("vis mask", OLY_TargetVis(3, 16) == OLY_TVIS_MASK && OLY_TargetVis(31, 32) == OLY_TVIS_MASK);
        CHECK("vis owner", OLY_TargetSeenBy(OLY_TargetVis(3, 16), 3, 3, 3, qfalse));
        CHECK("vis follower", OLY_TargetSeenBy(OLY_TargetVis(3, 16), 3, 5, 3, qtrue));
        CHECK("vis free spectator", !OLY_TargetSeenBy(OLY_TargetVis(3, 16), 3, 5, 5, qtrue));
        CHECK("vis other player", !OLY_TargetSeenBy(OLY_TargetVis(3, 16), 3, 4, 4, qfalse));
        // over 32 slots the mask would stop the server: the owner alone
        CHECK("vis single", OLY_TargetVis(3, 64) == OLY_TVIS_SINGLE && OLY_TargetVis(40, 64) == OLY_TVIS_SINGLE);
        CHECK("vis single owner", OLY_TargetSeenBy(OLY_TVIS_SINGLE, 3, 3, 3, qfalse));
        CHECK("vis single follower", !OLY_TargetSeenBy(OLY_TVIS_SINGLE, 3, 5, 3, qtrue));
    }

    {
        // O-39: the solo view. Players 3 and 4; spectator 5 follows 3;
        // spectator 6 follows nobody (a free spectator: sees everyone).
        unsigned int freeViewers = 1u << 6;
        unsigned int shot = OLY_SoloMask(3, freeViewers, qfalse);  // 3's body, rails, rockets
        unsigned int ev = OLY_SoloMask(3, freeViewers, qtrue);     // 3's footstep, sent to the others
        int vis = OLY_TargetVis(3, 16);

        CHECK("solo flags", (OLY_VIEW_SOLO & OLY_VIEW_SOLO_PLAYERS) && (OLY_VIEW_SOLO & OLY_VIEW_SOLO_SHOTS) &&
                                OLY_VIEW_SOLO_PLAYERS != OLY_VIEW_SOLO_SHOTS);
        CHECK("solo mask", shot == ((1u << 3) | (1u << 6)) && ev == (1u << 6));
        CHECK("solo owner sees own", OLY_SoloSeenBy(vis, shot, 3, qfalse, 3, 3, qfalse));
        CHECK("solo other player", !OLY_SoloSeenBy(vis, shot, 3, qfalse, 4, 4, qfalse));
        CHECK("solo follower", OLY_SoloSeenBy(vis, shot, 3, qfalse, 5, 3, qtrue));
        CHECK("solo follower of the other", !OLY_SoloSeenBy(vis, OLY_SoloMask(4, freeViewers, qfalse), 4, qfalse, 5, 3, qtrue));
        CHECK("solo free spectator", OLY_SoloSeenBy(vis, shot, 3, qfalse, 6, 6, qtrue));
        // own events: the owner and the followers play them from the playerState
        CHECK("solo event owner", !OLY_SoloSeenBy(vis, ev, 3, qtrue, 3, 3, qfalse));
        CHECK("solo event follower", !OLY_SoloSeenBy(vis, ev, 3, qtrue, 5, 3, qtrue));
        CHECK("solo event other", !OLY_SoloSeenBy(vis, ev, 3, qtrue, 4, 4, qfalse));
        CHECK("solo event free spectator", OLY_SoloSeenBy(vis, ev, 3, qtrue, 6, 6, qtrue));
        // no free spectators: the owner's view alone
        CHECK("solo mask alone", OLY_SoloMask(3, 0, qfalse) == (1u << 3) && OLY_SoloMask(3, 0, qtrue) == 0);
        CHECK("solo mask slot 31", OLY_SoloMask(31, 0, qfalse) == (1u << 31));
        // over 32 slots: the owner alone, own events to nobody
        CHECK("solo single owner", OLY_SoloSeenBy(OLY_TVIS_SINGLE, 0, 3, qfalse, 3, 3, qfalse));
        CHECK("solo single other", !OLY_SoloSeenBy(OLY_TVIS_SINGLE, 0, 3, qfalse, 4, 4, qfalse));
        CHECK("solo single free spectator", !OLY_SoloSeenBy(OLY_TVIS_SINGLE, 0, 3, qfalse, 6, 6, qtrue));
        CHECK("solo single event", !OLY_SoloSeenBy(OLY_TVIS_SINGLE, 0, 3, qtrue, 6, 6, qtrue) &&
                                       !OLY_SoloSeenBy(OLY_TVIS_SINGLE, 0, 3, qtrue, 3, 3, qfalse));
    }

    TestMoveJumpRules();  // O-30
    TestTeamEvents();     // O-33
    TestReview();         // O-53

    printf("olympics records: all checks passed (%s)\n", root);
    return 0;
}
