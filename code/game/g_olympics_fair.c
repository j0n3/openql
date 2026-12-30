// Olympics fair play (O-53), the game side: what each run did (speed,
// height, timing, position jumps), the flags a mark gets from it, the run's
// input log saved next to the records, the server's replay of that log, and
// oly_review for admins. Marks are never rejected here: see g_olympics_fair.h.
//
// The run log: from the last command before an attempt runs (the attempt
// armed, or idle) every command the server moves the player with, what the
// server changed in between (pushes, teleports, freezes), and checkpoints of
// where the move put the player. Kept in memory per client and written to
// olympics/runs/<pool>/<key>/<id>.run when the mark is a new personal best
// in the board's top 10, or flagged.

#include "g_olympics_local.h"
#include "g_olympics_fair.h"

vmCvar_t oly_testMarks;  // tests: bots' marks are saved (guid pool), cheats or not
vmCvar_t oly_testFlag;   // tests: every mark saved gets this flag (a name from olyFlagNames)
vmCvar_t oly_runLogs;    // 0: no run logs written (and no replays)

typedef struct {
    qboolean logging;     // a log is open (the run so far)
    olyRunWriter_t w;
    olyRunStats_t stats;
    float startZ;
    olyRunSync_t post;    // the state after the last move
    qboolean havePost;
    vec3_t preOrigin;     // before this move
    float preSpeed;
    int preTime;
    int lastRawTime;      // the last command's time as the client sent it
    int frameTime;        // the server frame of the last command, and command time moved in it
    int frameMsec;
    qboolean frameBurst;
    int sinceCheck;
} olyFairClient_t;

static olyFairClient_t olyFair[MAX_CLIENTS];

// The replay: one log at a time, a few hundred commands a server frame.
#define OLYF_MAX_JOBS 4

typedef struct {
    qboolean used;
    byte data[OLYRL_MAX_FILE];
    int len;
    olyRunHeader_t h;
    int pos;
    usercmd_t last;
    playerState_t ps;
    char rules[32];       // the rules when it was queued: a change stops it
    char name[MAX_NETNAME];
    int cmds, checks;
    float worst;
} olyResimJob_t;

static olyResimJob_t olyJobs[OLYF_MAX_JOBS];
static int olyJobHead;
static byte olyRunFile[OLYRL_MAX_FILE];

void OLYF_RegisterCvars(void) {
    trap_Cvar_Register(&oly_testMarks, "oly_testMarks", "0", 0);
    trap_Cvar_Register(&oly_testFlag, "oly_testFlag", "", 0);
    trap_Cvar_Register(&oly_runLogs, "oly_runLogs", "1", CVAR_ARCHIVE);
}

void OLYF_UpdateCvars(void) {
    trap_Cvar_Update(&oly_testMarks);
    trap_Cvar_Update(&oly_testFlag);
    trap_Cvar_Update(&oly_runLogs);
}

void OLYF_Init(void) {
    Com_Memset(olyFair, 0, sizeof(olyFair));
    Com_Memset(olyJobs, 0, sizeof(olyJobs));
    olyJobHead = 0;
}

void OLYF_ClientGone(int clientNum) {
    if (clientNum >= 0 && clientNum < MAX_CLIENTS) {
        olyFair[clientNum].logging = qfalse;
        olyFair[clientNum].havePost = qfalse;
        olyFair[clientNum].lastRawTime = 0;
    }
}

static qboolean OLYF_Running(int clientNum) {
    const olyClient_t *oc = &olyClients[clientNum];

    return OLY_Live() && (oc->state == ATT_RUNNING || oc->state == ATT_AIRBORNE);
}

static qboolean OLYF_Cheating(const gentity_t *ent) {
    return ent->client->noclip || (ent->flags & (FL_GODMODE | FL_NOTARGET)) ||
           trap_Cvar_VariableValue("timescale") != 1.0f;
}

// Right before the server moves a player (ClientThink_real): the command
// goes into the run's log, with what the server changed since the last move,
// and its timing is checked.
void OLY_PreMove(gentity_t *ent, pmove_t *pm, int rawServerTime) {
    int clientNum = ent - g_entities;
    olyFairClient_t *fc;
    playerState_t *ps = pm->ps;
    int moved = pm->cmd.serverTime - ps->commandTime;

    if (!OLY_Enabled() || clientNum < 0 || clientNum >= MAX_CLIENTS) {
        return;
    }
    fc = &olyFair[clientNum];
    if (!OLYF_Running(clientNum) || !fc->logging) {
        // not in an attempt (yet): the log starts again from here, so it
        // holds the run from the last command before it
        OLYRL_Begin(&fc->w, ps, PM_FixedMsec(), pm->tracemask);
        Com_Memset(&fc->stats, 0, sizeof(fc->stats));
        fc->startZ = ps->origin[2];
        fc->logging = qtrue;
        fc->havePost = qfalse;
        fc->sinceCheck = 0;
    } else if (fc->havePost) {
        olyRunSync_t now;

        OLYRL_SyncFromPS(&now, ps);
        if (memcmp(&now, &fc->post, sizeof(now))) {
            // the server changed the player since the last move: a push, a
            // teleporter, a freeze. A position jump with no teleporter (the
            // teleport bit flips on every teleport and respawn) is odd.
            if (!((now.eFlags ^ fc->post.eFlags) & EF_TELEPORT_BIT) &&
                Distance(now.origin, fc->post.origin) > OLYF_TELEPORT_SLACK) {
                fc->stats.teleports++;
            }
            OLYRL_Sync(&fc->w, &now);
        }
    }

    // timing: a command far ahead of or behind the server's clock (clamped),
    // a long gap since the last, or a burst of command time in one frame
    if (OLYF_Running(clientNum)) {
        if (rawServerTime > level.time + 200 || rawServerTime < level.time - 1000) {
            fc->stats.lagEvents++;
        } else if (fc->lastRawTime && rawServerTime - fc->lastRawTime > OLYF_LAG_GAP_MS) {
            fc->stats.lagEvents++;
        }
        if (fc->frameTime != level.time) {
            fc->frameTime = level.time;
            fc->frameMsec = 0;
            fc->frameBurst = qfalse;
        }
        fc->frameMsec += moved > 0 ? moved : 0;
        if (fc->frameMsec > OLYF_LAG_BURST_MS && !fc->frameBurst) {
            fc->frameBurst = qtrue;
            fc->stats.lagEvents++;
        }
        if (OLYF_Cheating(ent)) {
            fc->stats.cheats = qtrue;
        }
    }
    fc->lastRawTime = rawServerTime;

    OLYRL_Cmd(&fc->w, &pm->cmd);
    VectorCopy(ps->origin, fc->preOrigin);
    fc->preSpeed = VectorLength(ps->velocity);
    fc->preTime = ps->commandTime;
}

// Right after the move: where it put the player.
void OLY_PostMove(gentity_t *ent) {
    int clientNum = ent - g_entities;
    olyFairClient_t *fc;
    const playerState_t *ps = &ent->client->ps;
    float hspeed, dt, allowed;

    if (!OLY_Enabled() || clientNum < 0 || clientNum >= MAX_CLIENTS || !olyFair[clientNum].logging) {
        return;
    }
    fc = &olyFair[clientNum];
    OLYRL_SyncFromPS(&fc->post, ps);
    fc->havePost = qtrue;
    hspeed = sqrt(ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1]);
    if (hspeed > fc->stats.maxSpeed) {
        fc->stats.maxSpeed = hspeed;
    }
    if (ps->origin[2] - fc->startZ > fc->stats.maxRise) {
        fc->stats.maxRise = ps->origin[2] - fc->startZ;
    }
    // the move itself: never further than its speed takes it (and a step up)
    dt = (ps->commandTime - fc->preTime) * 0.001f;
    allowed = (fc->preSpeed > VectorLength(ps->velocity) ? fc->preSpeed : VectorLength(ps->velocity)) * dt +
              OLYF_TELEPORT_SLACK;
    if (OLYF_Running(clientNum) && Distance(ps->origin, fc->preOrigin) > allowed) {
        fc->stats.teleports++;
    }
    if (++fc->sinceCheck >= OLYRL_CHECK_EVERY) {
        fc->sinceCheck = 0;
        OLYRL_Check(&fc->w, ps->origin, ps->velocity);
    }
}

// The flags a mark gets (g_gametype_olympics.c OLY_RecordMark): its run, the
// event's thresholds, who made it (pool), and oly_testFlag.
int OLYF_MarkFlags(int clientNum, olyPool_t pool, int score, float stationLength) {
    const olyFairRule_t *rule;
    olyRunStats_t none;
    const olyRunStats_t *run = &none;
    int flags;

    Com_Memset(&none, 0, sizeof(none));
    if (clientNum >= 0 && clientNum < MAX_CLIENTS && olyFair[clientNum].logging) {
        run = &olyFair[clientNum].stats;
    }
    rule = OLYF_Rule(oly.event ? oly.event->name : NULL);
    flags = OLYF_Evaluate(rule, !Q_stricmp(OLYP_Name(), "cpm"), oly.event ? oly.event->higherIsBetter : qtrue, score,
                          stationLength, run);
    if (pool == OLY_POOL_UNVERIFIED) {
        flags |= OLYF_UNVERIFIED;
    } else if (pool == OLY_POOL_GUID) {
        flags |= OLYF_GUID;
    }
    if (oly_testFlag.string[0]) {
        flags |= OLYF_FlagByName(oly_testFlag.string);
    }
    return flags;
}

/*
==============================================================================
Run logs
==============================================================================
*/

static const char *OLYF_RunPath(olyPool_t pool, const char *key, uint64_t id) {
    char dir[OLY_KEY_LEN + 16];

    OLYF_KeyDir(key, dir, sizeof(dir));
    return va("olympics/runs/%s/%s/%s.run", olyPoolWords[pool], dir,
              pool == OLY_POOL_GUID ? va("%016llx", (unsigned long long)id) : va("%llu", (unsigned long long)id));
}

static void OLYF_QueueResim(const byte *data, int len, const char *name);

// A saved mark that made the board's top 10 or is flagged: its run's log
// goes next to the records, and the server replays it (pure movement events).
void OLYF_SaveRun(int clientNum, olyPool_t pool, uint64_t id, const char *key, int score, int flags) {
    olyFairClient_t *fc;
    fileHandle_t f;
    const char *path;
    int len;

    if (!oly_runLogs.integer || clientNum < 0 || clientNum >= MAX_CLIENTS || !olyFair[clientNum].logging) {
        return;
    }
    fc = &olyFair[clientNum];
    if (fc->havePost && fc->sinceCheck) {
        fc->sinceCheck = 0;
        OLYRL_Check(&fc->w, fc->post.origin, fc->post.velocity);  // where the last move ended
    }
    len = OLYRL_Finish(&fc->w, key, id, pool, score, flags, olyRunFile, sizeof(olyRunFile));
    if (len <= 0) {
        G_Printf("olympics: run log for %s too large, not saved\n", key);
        return;
    }
    path = OLYF_RunPath(pool, key, id);
    trap_FS_FOpenFile(path, &f, FS_WRITE);
    if (!f) {
        G_Printf("olympics: could not write %s\n", path);
        return;
    }
    trap_FS_Write(olyRunFile, len, f);
    trap_FS_FCloseFile(f);
    G_LogPrintf("OlyReview: run log %s, %d commands%s, %d bytes\n", path, fc->w.numCmds,
                fc->w.full ? " (truncated)" : "", len);
    if (oly.event && OLYF_Rule(oly.event->name)->resim) {
        OLYF_QueueResim(olyRunFile, len, g_entities[clientNum].client->pers.netname);
    }
}

/*
==============================================================================
The replay
==============================================================================
*/

static void OLYF_QueueResim(const byte *data, int len, const char *name) {
    olyResimJob_t *job = NULL;
    int i;

    for (i = 0; i < OLYF_MAX_JOBS; i++) {
        if (!olyJobs[i].used) {
            job = &olyJobs[i];
            break;
        }
    }
    if (!job) {
        G_LogPrintf("OlyReview: resim skipped, %d replays already waiting\n", OLYF_MAX_JOBS);
        return;
    }
    Com_Memset(job, 0, sizeof(*job));
    memcpy(job->data, data, len);
    job->len = len;
    if (!OLYRL_Open(job->data, job->len, &job->h) || job->h.psWords * 4 != (int)sizeof(playerState_t)) {
        G_LogPrintf("OlyReview: resim skipped, the run log does not read back\n");
        return;
    }
    memcpy(&job->ps, job->h.psData, sizeof(playerState_t));
    job->last.serverTime = job->ps.commandTime;
    OLYP_LiveRulesHash(job->rules, sizeof(job->rules));
    Q_strncpyz(job->name, name, sizeof(job->name));
    job->used = qtrue;
}

static void OLYF_ResimDone(olyResimJob_t *job, qboolean mismatch, const char *why) {
    if (mismatch) {
        OLYR_AddFlags((olyPool_t)job->h.pool, job->h.id, job->h.key, job->h.score, OLYF_RESIM_MISMATCH);
        G_LogPrintf("OlyReview: resim mismatch %s %s^7 %d: %s\n", job->h.key, job->name, job->h.score, why);
    } else if (why) {
        G_LogPrintf("OlyReview: resim skipped %s %s^7 %d: %s\n", job->h.key, job->name, job->h.score, why);
    } else {
        G_LogPrintf("OlyReview: resim ok %s %s^7 %d, %d commands, %d checks, off by %.3f at most%s\n", job->h.key,
                    job->name, job->h.score, job->cmds, job->checks, job->worst,
                    job->h.truncated ? " (truncated log)" : "");
    }
    job->used = qfalse;
}

// One job's next commands, through the game's own movement on this map.
static void OLYF_ResimStep(olyResimJob_t *job) {
    char rules[32];
    int budget = OLYF_RESIM_PER_FRAME;

    OLYP_LiveRulesHash(rules, sizeof(rules));
    if (strcmp(rules, job->rules)) {
        OLYF_ResimDone(job, qfalse, "the rules changed before it ran");
        return;
    }
    if (job->h.fixedMsec != PM_FixedMsec()) {
        OLYF_ResimDone(job, qfalse, "the run was not made with this server's fixed steps");
        return;
    }
    while (budget-- > 0) {
        olyRunRecord_t rec;
        qboolean bad;

        if (!OLYRL_Next(&job->h, &job->pos, &job->last, &rec, &bad)) {
            if (bad) {
                OLYF_ResimDone(job, qtrue, va("a bad record after %d commands", job->cmds));
            } else if (!job->checks) {
                OLYF_ResimDone(job, qfalse, "no checkpoint in the log");
            } else {
                OLYF_ResimDone(job, qfalse, NULL);
            }
            return;
        }
        if (rec.type == OLYRL_CMD) {
            pmove_t pm;

            Com_Memset(&pm, 0, sizeof(pm));
            pm.ps = &job->ps;
            pm.cmd = rec.cmd;
            // other players are not where they were: never in the way
            pm.tracemask = job->h.tracemask & ~CONTENTS_BODY;
            pm.trace = trap_Trace;
            pm.pointcontents = trap_PointContents;
            pm.noFootsteps = qtrue;
            if (pm.cmd.serverTime > job->ps.commandTime) {
                Pmove(&pm);
            }
            job->cmds++;
        } else if (rec.type == OLYRL_SYNC) {
            OLYRL_SyncToPS(&rec.sync, &job->ps);
        } else if (rec.type == OLYRL_CHECK) {
            float off = 0;
            int i;

            for (i = 0; i < 3; i++) {
                off = MAX(off, fabs(job->ps.origin[i] - rec.check[i]));
                off = MAX(off, fabs(job->ps.velocity[i] - rec.check[3 + i]));
            }
            job->checks++;
            job->worst = MAX(job->worst, off);
            if (off > OLYF_RESIM_TOLERANCE) {
                OLYF_ResimDone(job, qtrue,
                               va("off by %.2f at check %d (command %d): replay (%.1f %.1f %.1f), run (%.1f %.1f %.1f)",
                                  off, job->checks, job->cmds, job->ps.origin[0], job->ps.origin[1], job->ps.origin[2],
                                  rec.check[0], rec.check[1], rec.check[2]));
                return;
            }
        }
    }
}

// Every server frame (OLY_RunFrame): the replays waiting, one at a time.
void OLYF_RunFrame(void) {
    int i;

    for (i = 0; i < OLYF_MAX_JOBS; i++) {
        olyResimJob_t *job = &olyJobs[(olyJobHead + i) % OLYF_MAX_JOBS];

        if (job->used) {
            OLYF_ResimStep(job);
            if (!job->used) {
                olyJobHead = (olyJobHead + i + 1) % OLYF_MAX_JOBS;
            }
            return;
        }
    }
}

/*
==============================================================================
oly_review
==============================================================================
*/

static int olyReviewTo;  // the client asking, or -1: the server console

static void OLYF_Say(const char *msg) {
    if (olyReviewTo < 0) {
        G_Printf("%s\n", msg);
    } else {
        OLY_Print(olyReviewTo, msg);
    }
}

static qboolean OLYF_IsRecordEvent(const char *name) {
    const olyEvent_t *ev = OLY_FindEvent(name);

    return ev && !ev->noRecords && !strcmp(ev->name, name);
}

static void OLYF_ShowRow(int rank, const olyEvent_t *ev, const olyRecord_t *r) {
    char list[256];

    OLYF_FlagList(r->flags, qfalse, list, sizeof(list));
    OLYF_Say(va("  %2d. %s^7  %s  %.10s  %s%s", rank, r->name, OLY_FormatScore(ev->name, r->score), r->date,
                (r->flags & OLYF_REVIEW) ? "^3under review: " : "", (r->flags & OLYF_REVIEW) ? list : "ok"));
}

typedef struct {
    const olyEvent_t *ev;
    int shown;
} olyRejectedCtx_t;

static void OLYF_ShowRejected(int n, const char *key, const olyRecord_t *rec, void *ctx) {
    olyRejectedCtx_t *c = (olyRejectedCtx_t *)ctx;
    char list[256];

    (void)key;
    OLYF_FlagList(rec->flags, qfalse, list, sizeof(list));
    OLYF_Say(va("  #%d %s^7  %s  %.10s  %s", n, rec->name, OLY_FormatScore(c->ev->name, rec->score), rec->date,
                list[0] ? list : "-"));
    c->shown++;
}

static const char *const olyReviewUsage =
    "usage: oly_review list [event] [pool] | ok <event> <rank> [pool] | reject <event> <rank> [pool] | "
    "rejected [event] [pool] | restore <event> <n> [pool]; pool: verified, unverified or guid";

// oly_review, from the console (clientNum -1) or an admin's client.
void OLYF_ReviewCommand(int clientNum) {
    char args[6][64];
    const char *argv[6];
    const char *who;
    olyReviewArgs_t a;
    olyRecord_t rec;
    int argc = trap_Argc() - 1, i, pool, first, last, listed = 0;

    olyReviewTo = clientNum;
    who = clientNum < 0 ? "console" : va("%d \"%s^7\"", clientNum, g_entities[clientNum].client->pers.netname);
    if (argc < 1 || argc > 6) {
        OLYF_Say(olyReviewUsage);
        return;
    }
    for (i = 0; i < argc; i++) {
        trap_Argv(i + 1, args[i], sizeof(args[i]));
        argv[i] = args[i];
    }
    if (!OLYRV_Parse(argc, argv, OLYF_IsRecordEvent, &a)) {
        G_LogPrintf("OlyReview: %s refused: bad oly_review arguments\n", who);
        OLYF_Say(olyReviewUsage);
        return;
    }
    pool = a.pool >= 0 ? a.pool : (oly_requireSteamAuth.integer ? OLY_POOL_VERIFIED : OLY_POOL_UNVERIFIED);
    // list and rejected: every pool unless one is named
    first = a.pool >= 0 || (a.op != OLYRV_LIST && a.op != OLYRV_REJECTED) ? pool : 0;
    last = a.pool >= 0 || (a.op != OLYRV_LIST && a.op != OLYRV_REJECTED) ? pool : OLY_NUM_POOLS - 1;

    for (i = 0; i < OLY_NumEvents(); i++) {
        const olyEvent_t *ev = OLY_EventAt(i);
        char key[OLY_KEY_LEN];
        const olyRecord_t *recs;
        int p, count, r;

        if (!OLYF_IsRecordEvent(ev->name) || (a.event[0] && strcmp(a.event, ev->name))) {
            continue;
        }
        OLY_EventKeyNow(ev, key, sizeof(key));
        for (p = first; p <= last; p++) {
            switch (a.op) {
            case OLYRV_LIST: {
                int flagged = 0;

                count = OLYR_Board((olyPool_t)p, key, &recs);
                for (r = 0; r < count; r++) {
                    flagged += (recs[r].flags & OLYF_REVIEW) != 0;
                }
                if (!flagged && !a.event[0]) {
                    break;
                }
                listed++;
                OLYF_Say(va("%s, %s: %d marks, %d under review (%s)", ev->title, olyPoolWords[p], count, flagged, key));
                for (r = 0; r < count; r++) {
                    if ((recs[r].flags & OLYF_REVIEW) || a.event[0]) {
                        OLYF_ShowRow(r + 1, ev, &recs[r]);
                    }
                }
                break;
            }
            case OLYRV_REJECTED: {
                olyRejectedCtx_t ctx;

                ctx.ev = ev;
                ctx.shown = 0;
                if (OLYR_ListRejected((olyPool_t)p, key, NULL, NULL) || a.event[0]) {
                    listed++;
                    OLYF_Say(va("%s, %s: set aside (oly_review restore %s <n>):", ev->title, olyPoolWords[p],
                                ev->name));
                    OLYR_ListRejected((olyPool_t)p, key, OLYF_ShowRejected, &ctx);
                    if (!ctx.shown) {
                        OLYF_Say("  (none)");
                    }
                }
                break;
            }
            case OLYRV_OK: {
                char list[256];

                if (!OLYR_ReviewOk((olyPool_t)p, key, a.rank, &rec)) {
                    OLYF_Say(va("No mark at rank %d of %s (%s).", a.rank, ev->name, olyPoolWords[p]));
                    break;
                }
                OLYF_FlagList(rec.flags & OLYF_REVIEW, qfalse, list, sizeof(list));
                G_LogPrintf("OlyReview: %s: ok %s %s rank %d: %s^7 %d (flags cleared: %s)\n", who, key,
                            olyPoolWords[p], a.rank, rec.name, rec.score, list[0] ? list : "-");
                OLYF_Say(va("Cleared: %s^7 %s, rank %d of %s (%s).", rec.name, OLY_FormatScore(ev->name, rec.score),
                            a.rank, ev->name, olyPoolWords[p]));
                break;
            }
            case OLYRV_REJECT:
                if (!OLYR_Reject((olyPool_t)p, key, a.rank, &rec)) {
                    OLYF_Say(va("No mark at rank %d of %s (%s).", a.rank, ev->name, olyPoolWords[p]));
                    break;
                }
                G_LogPrintf("OlyReview: %s: reject %s %s rank %d: %s^7 %d\n", who, key, olyPoolWords[p], a.rank,
                            rec.name, rec.score);
                OLYF_Say(va("Set aside: %s^7 %s (oly_review rejected %s, then restore to undo).", rec.name,
                            OLY_FormatScore(ev->name, rec.score), ev->name));
                break;
            case OLYRV_RESTORE:
                switch (OLYR_Restore((olyPool_t)p, key, a.rank, &rec)) {
                case 1:
                    G_LogPrintf("OlyReview: %s: restore %s %s #%d: %s^7 %d\n", who, key, olyPoolWords[p], a.rank,
                                rec.name, rec.score);
                    OLYF_Say(va("Restored: %s^7 %s.", rec.name, OLY_FormatScore(ev->name, rec.score)));
                    break;
                case -1:
                    OLYF_Say(va("%s^7 has a better mark now; #%d stays set aside.", rec.name, a.rank));
                    break;
                default:
                    OLYF_Say(va("No mark #%d set aside for %s (%s).", a.rank, ev->name, olyPoolWords[p]));
                    break;
                }
                break;
            default:
                break;
            }
        }
    }
    if ((a.op == OLYRV_LIST || a.op == OLYRV_REJECTED) && !listed) {
        OLYF_Say(a.op == OLYRV_LIST ? "No marks under review on this map's boards." : "No marks set aside.");
    }
}
