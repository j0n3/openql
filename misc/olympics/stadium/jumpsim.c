/*
 * Jump simulator for the colour platforms: runs the game's own player
 * physics (bg_pmove.c, default Quake Live movement, 125 fps commands) on a
 * flat floor with a bot that strafe-jumps, and prints where it lands.
 *
 *   jumpsim <run-up units> <speed cap> <jumps> [<last jump's speed cap> [<physics>]]
 *
 * physics: "ql" (default, Quake Live's VQL defaults, as the levels were
 * designed), or an Olympics preset, "vq3" or "cpm" (O-26,
 * code/game/g_olympics_physics.h). The bot holds jump; under a preset with no
 * auto hop it still hops on landing, as a player pressing jump again.
 *
 * The bot stands still, runs (and circle-strafes) for the run-up, then holds
 * jump: each command it picks the keys and view angle that most increase its
 * speed along +x without going over the speed cap (which can rise jump by
 * jump, from the first cap to the last).
 * Like a person, it strafes to one side for a whole jump (forward+side or
 * side alone) and switches side on each landing.
 * Output: one line per landing, "x y speed".
 *
 *   jumpsim drop <geometry file> <pilot> [<physics> [<aim error>]]
 *
 * O-59, the controlled fall: the player walks off the top onto each dome in
 * turn, in a world of brushes (the geometry file, from
 * "python3 -m venues.jumps dropsim <file>" in misc/olympics/stadium: the
 * start, the domes as gates and every brush's planes), traced box against
 * brush as cm_trace.c does. pilot: "flow" (land, keep running: the line
 * from dome to dome) or a pause in ms ("400": stop dead on each dome, wait,
 * then run off). aim error: units the pilot aims to the side of each next
 * dome's top (alternating sides). Output: a line per landing, then
 * "result <ms or -> <why>".
 *
 * Build (repository root):
 *   cc -DQAGAME -O2 -Icode/game misc/olympics/stadium/jumpsim.c code/game/bg_pmove.c code/game/bg_slidemove.c \
 *      code/game/bg_misc.c code/qcommon/q_math.c code/qcommon/q_shared.c -lm -o build/jumpsim
 */
#include "../../../code/qcommon/q_shared.h"
#include "../../../code/game/bg_public.h"
#include "../../../code/game/g_olympics_physics.h"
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

/* infinite floor: everything below z = 0 is solid */
static void FloorTrace(trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                       int pass, int mask) {
    float zs = start[2] + (mins ? mins[2] : 0);
    float ze = end[2] + (mins ? mins[2] : 0);

    (void)maxs;
    (void)pass;
    (void)mask;
    memset(tr, 0, sizeof(*tr));
    tr->entityNum = ENTITYNUM_NONE;
    tr->fraction = 1.0f;
    VectorCopy(end, tr->endpos);
    if (zs < 0) {
        tr->startsolid = tr->allsolid = qtrue;
        tr->fraction = 0;
        VectorCopy(start, tr->endpos);
        tr->entityNum = ENTITYNUM_WORLD;
        VectorSet(tr->plane.normal, 0, 0, 1);
        return;
    }
    if (ze < 0) {
        float f = zs / (zs - ze);
        int i;

        tr->fraction = f;
        for (i = 0; i < 3; i++) {
            tr->endpos[i] = start[i] + f * (end[i] - start[i]);
        }
        tr->entityNum = ENTITYNUM_WORLD;
        tr->contents = CONTENTS_SOLID;
        VectorSet(tr->plane.normal, 0, 0, 1);
        tr->plane.dist = 0;
        tr->plane.type = PLANE_Z;
    }
}

static int FloorContents(const vec3_t p, int pass) {
    (void)pass;
    return p[2] < 0 ? CONTENTS_SOLID : 0;
}

static void Step(playerState_t *ps, int forward, int right, int up, float yaw, int msec) {
    pmove_t pm;

    memset(&pm, 0, sizeof(pm));
    pm.ps = ps;
    pm.cmd.serverTime = ps->commandTime + msec;
    pm.cmd.forwardmove = (signed char)forward;
    pm.cmd.rightmove = (signed char)right;
    pm.cmd.upmove = (signed char)up;
    pm.cmd.weapon = WP_GAUNTLET;
    pm.cmd.angles[YAW] = ANGLE2SHORT(yaw) - ps->delta_angles[YAW];
    pm.tracemask = MASK_PLAYERSOLID;
    pm.trace = FloorTrace;
    pm.pointcontents = FloorContents;
    Pmove(&pm);
}

/* an Olympics preset's movement cvars, as the game's handlers set them */
static int ApplyPhysics(const char *name, playerState_t *ps) {
    static const struct {
        const char *cvar;
        void (*setFloat)(float);
        void (*setInt)(int);
    } setters[] = {
        {"pmove_AirAccel", PM_SetAirAccel, NULL}, {"pmove_AirStopAccel", PM_SetAirStopAccel, NULL},
        {"pmove_StrafeAccel", PM_SetStrafeAccel, NULL}, {"pmove_WishSpeed", PM_SetWishSpeed, NULL},
        {"pmove_WalkAccel", PM_SetWalkAccel, NULL}, {"pmove_WalkFriction", PM_SetWalkFriction, NULL},
        {"pmove_CircleStrafeFriction", PM_SetCircleStrafeFriction, NULL},
        {"pmove_JumpVelocity", PM_SetJumpVelocity, NULL}, {"pmove_JumpVelocityMax", PM_SetJumpVelocityMax, NULL},
        {"pmove_ChainJump", NULL, PM_SetChainJump}, {"pmove_ChainJumpVelocity", PM_SetChainJumpVelocity, NULL},
        {"pmove_StepJumpVelocity", PM_SetStepJumpVelocity, NULL},
        {"pmove_JumpVelocityScaleAdd", PM_SetJumpVelocityScaleAdd, NULL},
        {"pmove_JumpVelocityTimeThreshold", PM_SetJumpVelocityTimeThreshold, NULL},
        {"pmove_JumpVelocityTimeThresholdOffset", PM_SetJumpVelocityTimeThresholdOffset, NULL},
        {"pmove_JumpTimeDeltaMin", PM_SetJumpTimeDeltaMin, NULL}, {"pmove_RampJump", NULL, PM_SetRampJump},
        {"pmove_RampJumpScale", PM_SetRampJumpScale, NULL}, {"pmove_StepJump", NULL, PM_SetStepJump},
        {"pmove_CrouchStepJump", NULL, PM_SetCrouchStepJump}, {"pmove_AirSteps", NULL, PM_SetAirSteps},
        {"pmove_AirStepFriction", PM_SetAirStepFriction, NULL}, {"pmove_StepHeight", PM_SetStepHeight, NULL},
        {"pmove_BunnyHop", NULL, PM_SetBunnyHop}, {"pmove_WaterSwimScale", PM_SetWaterSwimScale, NULL},
        {"pmove_WaterWadeScale", PM_SetWaterWadeScale, NULL},
    };
    const olyPhysics_t *phys;
    const char *v;
    int i;

    if (!Q_stricmp(name, "ql")) {
        return 1;
    }
    phys = OLY_FindPhysics(name);
    if (!phys) {
        return 0;
    }
    for (i = 0; i < (int)(sizeof(setters) / sizeof(setters[0])); i++) {
        v = OLY_PhysicsValue(phys, setters[i].cvar);
        if (!v) {
            continue;
        }
        if (setters[i].setFloat) {
            setters[i].setFloat(atof(v));
        } else {
            setters[i].setInt(atoi(v));
        }
    }
    PM_SetAutoHop(1);  /* the bot holds jump: a player presses it again on landing */
    if (atof(OLY_PhysicsValue(phys, "pmove_AirControl"))) {
        ps->pm_flags |= PMF_PROMODE;  /* as ClientSpawn sets it */
    }
    return 1;
}

/* O-59: a world of convex brushes (drop mode) */
#define MAX_BRUSHES 256
#define SURFACE_CLIP_EPSILON 0.125f  /* cm_local.h */
#define MAX_SIDES 32
typedef struct {
    int numPlanes;
    vec3_t normal[MAX_SIDES];
    float dist[MAX_SIDES];
} simBrush_t;
static simBrush_t brushes[MAX_BRUSHES];
static int numBrushes;
static vec3_t dropStart;
static float gates[16][4];  /* x y z(standing on top) radius */
static int numGates;

static void BrushTrace(trace_t *tr, const simBrush_t *b, const vec3_t start, const vec3_t mins, const vec3_t maxs,
                       const vec3_t end) {
    float enterFrac = -1, leaveFrac = 1, d1, d2, f, dist;
    int i, j, clip = -1;
    qboolean getout = qfalse, startout = qfalse;
    vec3_t corner;

    for (i = 0; i < b->numPlanes; i++) {
        const float *n = b->normal[i];

        for (j = 0; j < 3; j++) {
            corner[j] = n[j] < 0 ? maxs[j] : mins[j];
        }
        dist = b->dist[i] - DotProduct(corner, n);
        d1 = DotProduct(start, n) - dist;
        d2 = DotProduct(end, n) - dist;
        if (d2 > 0) {
            getout = qtrue;
        }
        if (d1 > 0) {
            startout = qtrue;
        }
        if (d1 > 0 && (d2 >= SURFACE_CLIP_EPSILON || d2 >= d1)) {
            return;
        }
        if (d1 <= 0 && d2 <= 0) {
            continue;
        }
        if (d1 > d2) {
            f = (d1 - SURFACE_CLIP_EPSILON) / (d1 - d2);
            if (f < 0) {
                f = 0;
            }
            if (f > enterFrac) {
                enterFrac = f;
                clip = i;
            }
        } else {
            f = (d1 + SURFACE_CLIP_EPSILON) / (d1 - d2);
            if (f > 1) {
                f = 1;
            }
            if (f < leaveFrac) {
                leaveFrac = f;
            }
        }
    }
    if (!startout) {
        tr->startsolid = qtrue;
        if (!getout) {
            tr->allsolid = qtrue;
            tr->fraction = 0;
            tr->contents = CONTENTS_SOLID;
        }
        return;
    }
    if (enterFrac < leaveFrac && enterFrac > -1 && enterFrac < tr->fraction) {
        if (enterFrac < 0) {
            enterFrac = 0;
        }
        tr->fraction = enterFrac;
        VectorCopy(b->normal[clip], tr->plane.normal);
        tr->plane.dist = b->dist[clip];
        tr->contents = CONTENTS_SOLID;
        tr->entityNum = ENTITYNUM_WORLD;
    }
}

static void BrushWorldTrace(trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                            int pass, int mask) {
    static const vec3_t zero = {0, 0, 0};
    int i;

    (void)pass;
    (void)mask;
    memset(tr, 0, sizeof(*tr));
    tr->fraction = 1;
    tr->entityNum = ENTITYNUM_NONE;
    for (i = 0; i < numBrushes; i++) {
        BrushTrace(tr, &brushes[i], start, mins ? mins : zero, maxs ? maxs : zero, end);
        if (tr->allsolid) {
            break;
        }
    }
    if (tr->allsolid) {
        VectorCopy(start, tr->endpos);
        tr->entityNum = ENTITYNUM_WORLD;
        return;
    }
    for (i = 0; i < 3; i++) {
        tr->endpos[i] = start[i] + tr->fraction * (end[i] - start[i]);
    }
}

static int BrushWorldContents(const vec3_t p, int pass) {
    int i, k;

    (void)pass;
    for (i = 0; i < numBrushes; i++) {
        for (k = 0; k < brushes[i].numPlanes && DotProduct(p, brushes[i].normal[k]) <= brushes[i].dist[k]; k++) {
        }
        if (k == brushes[i].numPlanes) {
            return CONTENTS_SOLID;
        }
    }
    return 0;
}

static int LoadGeometry(const char *path) {
    FILE *f = fopen(path, "r");
    char word[16];
    int n, k;

    if (!f) {
        return 0;
    }
    /* the grass: everything below z = -8 */
    brushes[0].numPlanes = 6;
    for (k = 0; k < 6; k++) {
        VectorClear(brushes[0].normal[k]);
        brushes[0].normal[k][k / 2] = k & 1 ? -1 : 1;
        brushes[0].dist[k] = k == 4 ? -8 : 65536;
    }
    numBrushes = 1;
    while (fscanf(f, "%15s", word) == 1) {
        if (!strcmp(word, "start")) {
            if (fscanf(f, "%f %f %f", &dropStart[0], &dropStart[1], &dropStart[2]) != 3) {
                break;
            }
        } else if (!strcmp(word, "gate") && numGates < 16) {
            if (fscanf(f, "%f %f %f %f", &gates[numGates][0], &gates[numGates][1], &gates[numGates][2],
                       &gates[numGates][3]) != 4) {
                break;
            }
            numGates++;
        } else if (!strcmp(word, "brush") && numBrushes < MAX_BRUSHES) {
            simBrush_t *b = &brushes[numBrushes++];

            if (fscanf(f, "%d", &n) != 1 || n > MAX_SIDES) {
                break;
            }
            b->numPlanes = n;
            for (k = 0; k < n; k++) {
                if (fscanf(f, "%f %f %f %f", &b->normal[k][0], &b->normal[k][1], &b->normal[k][2], &b->dist[k]) != 4) {
                    fclose(f);
                    return 0;
                }
            }
        }
    }
    fclose(f);
    return numGates > 0;
}

static void DropStep(playerState_t *ps, int forward, int right, float yaw) {
    pmove_t pm;

    memset(&pm, 0, sizeof(pm));
    pm.ps = ps;
    pm.cmd.serverTime = ps->commandTime + 8;
    pm.cmd.forwardmove = (signed char)forward;
    pm.cmd.rightmove = (signed char)right;
    pm.cmd.weapon = WP_GAUNTLET;
    pm.cmd.angles[YAW] = ANGLE2SHORT(yaw) - ps->delta_angles[YAW];
    pm.tracemask = MASK_PLAYERSOLID;
    pm.trace = BrushWorldTrace;
    pm.pointcontents = BrushWorldContents;
    Pmove(&pm);
}

static int ApplyPhysics(const char *name, playerState_t *ps);
static float HSpeed(const playerState_t *ps);

/* where a body at p moving at v comes down to height z (OLY_LandingPoint) */
static int LandingPoint(const float *p, const float *v, float z, float g, float *out) {
    float dz = p[2] - z, d = v[2] * v[2] + 2 * g * dz, t;

    if (d < 0) {
        return 0;
    }
    t = (v[2] + sqrt(d)) / g;
    if (t < 0) {
        return 0;
    }
    out[0] = p[0] + v[0] * t;
    out[1] = p[1] + v[1] * t;
    return 1;
}

/* the dome under p (standing on it), -1: none (the top or the grass) */
static int DomeUnder(const float *p) {
    int k;

    for (k = 0; k < numGates; k++) {
        float dx = p[0] - gates[k][0], dy = p[1] - gates[k][1];

        if (dx * dx + dy * dy <= (gates[k][3] + 16) * (gates[k][3] + 16) && p[2] <= gates[k][2] + 2 &&
            p[2] >= gates[k][2] - gates[k][3]) {
            return k;
        }
    }
    return -1;
}

static int RunDrop(int argc, char **argv) {
    playerState_t ps;
    int pause = argc > 3 && strcmp(argv[3], "flow") ? atoi(argv[3]) : -1;
    float aimErr = argc > 5 ? atof(argv[5]) : 0;
    int next = 0, t, wasAir = 0, started = 0, startTime = 0, stillSince = -1, seq, verbose = !getenv("QUIET");
    float yaw = 90, aim[3], prevVz = 0;
    int errFor = -1, seedRand = getenv("SEED") ? (srand(atoi(getenv("SEED"))), 1) : 0;
    float errX = 0, errY = 0;
    int phase = 0, lastFwd = 127, decide = getenv("DECIDE") ? atoi(getenv("DECIDE")) : 3;

    if (!LoadGeometry(argv[2])) {
        fprintf(stderr, "cannot read %s\n", argv[2]);
        return 1;
    }
    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    VectorCopy(dropStart, ps.origin);
    ps.origin[2] += 0.125f;
    ps.groundEntityNum = ENTITYNUM_WORLD;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    ps.commandTime = 1000;
    if (!ApplyPhysics(argc > 4 ? argv[4] : "vq3", &ps)) {
        fprintf(stderr, "unknown physics\n");
        return 1;
    }
    seq = ps.eventSequence;
    for (t = 0; t < 125 * 60; t++) {
        int onGround = ps.groundEntityNum != ENTITYNUM_NONE, fwd = 127, k;
        float land[2];

        if (next != errFor) {
            /* SEED: a random error each dome, any way, up to aim error; else to the side, alternating */
            float a = seedRand ? (rand() / (float)RAND_MAX) * 2 * M_PI : 0;
            float e = seedRand ? aimErr * sqrt(rand() / (float)RAND_MAX) : ((next & 1) ? aimErr : -aimErr);

            errFor = next;
            errX = e * cos(a);
            errY = e * sin(a);
        }
        aim[0] = gates[next][0] + errX;
        aim[1] = gates[next][1] + errY;
        aim[2] = gates[next][2];
        if (t % decide) {
            /* a bot decides once a server frame; the command holds till the next */
        } else if (onGround) {
            const float *goal = aim;
            float speed = 320, gx, gy, gd, wx, wy;

            if (pause >= 0 && started) {
                /* careful: stop dead, walk to the top, wait, then run */
                if (phase == 0 && HSpeed(&ps) < 5) {
                    phase = 1;
                }
                if (phase == 1) {
                    goal = gates[next - 1];
                    if (fabs(ps.origin[0] - goal[0]) < 6 && fabs(ps.origin[1] - goal[1]) < 6 && HSpeed(&ps) < 5) {
                        phase = 2;
                        stillSince = ps.commandTime;
                    }
                }
                if (phase == 2 && ps.commandTime - stillSince >= pause) {
                    phase = 3;
                }
            }
            gx = goal[0] - ps.origin[0];
            gy = goal[1] - ps.origin[1];
            gd = sqrt(gx * gx + gy * gy);
            if (goal != aim && gd < 80) {
                speed = 4 * gd;  /* slow down onto the top */
            }
            /* the velocity wanted: run at the goal; push toward what is missing */
            wx = gd > 0.1f ? gx / gd * speed - ps.velocity[0] : -ps.velocity[0];
            wy = gd > 0.1f ? gy / gd * speed - ps.velocity[1] : -ps.velocity[1];
            if (started && pause >= 0 && phase == 0 && HSpeed(&ps) > 80) {
                yaw = atan2(-ps.velocity[1], -ps.velocity[0]) * 180 / M_PI;  /* brake: run against the slide */
            } else if (started && pause >= 0 && (phase == 0 || phase == 2)) {
                fwd = 0;
            } else if (wx * wx + wy * wy > 40 * 40) {
                yaw = atan2(wy, wx) * 180 / M_PI;
            } else if (speed < 10) {
                fwd = 0;
            } else {
                yaw = atan2(gy, gx) * 180 / M_PI;
            }
        } else if (LandingPoint(ps.origin, ps.velocity, aim[2], ps.gravity, land)) {
            float dx = aim[0] - land[0], dy = aim[1] - land[1];

            phase = 0;
            if (dx * dx + dy * dy > 8 * 8) {
                yaw = atan2(dy, dx) * 180 / M_PI;
            } else {
                fwd = 0;
            }
        }
        if (t % decide == 0) {
            lastFwd = fwd;
        } else {
            fwd = lastFwd;
        }
        prevVz = ps.velocity[2];
        DropStep(&ps, fwd, 0, yaw);
        if (getenv("TRACE")) {
            printf("  t %4d next %d %s pos %6.0f %6.0f %5.0f vel %4.0f %4.0f %4.0f fwd %d yaw %4.0f\n",
                   ps.commandTime - 1000, next, ps.groundEntityNum == ENTITYNUM_NONE ? "air" : "gnd", ps.origin[0],
                   ps.origin[1], ps.origin[2], ps.velocity[0], ps.velocity[1], ps.velocity[2], fwd, yaw);
        }
        for (k = seq; k < ps.eventSequence; k++) {
            int ev = ps.events[k & (MAX_PS_EVENTS - 1)] & ~EV_EVENT_BITS;

            if (ev == EV_FALL_MEDIUM || ev == EV_FALL_FAR) {
                printf("result - hurt landing (%s) at %.0f %.0f %.0f, dome %d\n",
                       ev == EV_FALL_FAR ? "far" : "medium", ps.origin[0], ps.origin[1], ps.origin[2], next);
                return 0;
            }
        }
        seq = ps.eventSequence;
        if (ps.groundEntityNum == ENTITYNUM_NONE) {
            if (!started) {
                started = 1;
                startTime = ps.commandTime;
            }
            wasAir = 1;
        } else if (wasAir) {
            int d = DomeUnder(ps.origin);
            float dx = ps.origin[0] - gates[next][0], dy = ps.origin[1] - gates[next][1];

            wasAir = 0;
            if (d == next) {
                if (verbose) {
                    /* PM_CrashLand's delta, roughly: over 42 hurts */
                    printf("dome %d at %+5.0f %+5.0f off its top (%.0f of %g), %.0f below it, %.2f s, %.0f u/s, "
                           "delta %.0f\n", next, dx, dy, sqrt(dx * dx + dy * dy), gates[next][3],
                           gates[next][2] - ps.origin[2], (ps.commandTime - startTime) / 1000.0, HSpeed(&ps),
                           prevVz * prevVz * 0.0001);
                }
                stillSince = -1;
                if (++next == numGates) {
                    printf("result %d ms\n", ps.commandTime - startTime);
                    return 0;
                }
            } else if (d != next - 1 || d < 0) {
                printf("result - missed dome %d (landed at %.0f %.0f %.0f)\n", next, ps.origin[0], ps.origin[1],
                       ps.origin[2]);
                return 0;
            }
        }
    }
    printf("result - time is up\n");
    return 0;
}

static float HSpeed(const playerState_t *ps) {
    return sqrt(ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1]);
}

int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "drop")) {
        return RunDrop(argc, argv);
    }
    {
    static const int keys[][2] = {{127, 0}, {127, 127}, {127, -127}, {0, 127}, {0, -127}};
    float runUp = argc > 1 ? atof(argv[1]) : 128;
    float cap = argc > 2 ? atof(argv[2]) : 10000;
    int jumps = argc > 3 ? atoi(argv[3]) : 10;
    float capEnd = argc > 4 ? atof(argv[4]) : cap;
    float capStart = cap;
    playerState_t ps;
    int landings = 0, t, wasAir = 0, side = 1;

    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    ps.origin[2] = 24.125f;
    ps.groundEntityNum = ENTITYNUM_WORLD;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    ps.commandTime = 1000;
    if (!ApplyPhysics(argc > 5 ? argv[5] : "ql", &ps)) {
        fprintf(stderr, "unknown physics %s (ql, vq3 or cpm)\n", argv[5]);
        return 1;
    }

    for (t = 0; t < 125 * 30 && landings < jumps; t++) {
        int up = ps.origin[0] >= runUp ? 127 : 0;
        float heading = HSpeed(&ps) > 1 ? atan2(ps.velocity[1], ps.velocity[0]) * 180 / M_PI : 0;
        float bestYaw = 0, bestScore = -1e9f;
        int bestK = 0, k;
        float d;

        cap = jumps > 1 ? capStart + (capEnd - capStart) * landings / (jumps - 1) : capStart;
        {
            for (k = 0; k < 5; k++) {
                if (k && (keys[k][1] > 0) != (side > 0)) {
                    continue;  /* this jump's side only */
                }
                for (d = -90; d <= 90; d += 0.5f) {
                    playerState_t trial = ps;
                    float score;

                    Step(&trial, keys[k][0], keys[k][1], up, heading + d, 8);
                    /* fastest along +x, but never above the cap */
                    score = trial.velocity[0] - 10 * (HSpeed(&trial) > cap ? HSpeed(&trial) - cap : 0);
                    if (score > bestScore) {
                        bestScore = score;
                        bestK = k;
                        bestYaw = heading + d;
                    }
                }
            }
        }
        Step(&ps, keys[bestK][0], keys[bestK][1], up, bestYaw, 8);
        if (ps.groundEntityNum == ENTITYNUM_NONE) {
            wasAir = 1;
        } else if (wasAir) {
            wasAir = 0;
            side = -side;
            landings++;
            printf("%.1f %.1f %.1f\n", ps.origin[0], ps.origin[1], HSpeed(&ps));
        }
    }
    return 0;
    }
}
