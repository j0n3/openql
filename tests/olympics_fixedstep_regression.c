/*
 * O-53: fixed-step movement makes marks independent of the client's frame
 * rate. Runs the game's own player physics (bg_pmove.c) on a flat floor with
 * the same input at 60, 125, 250 and 333 commands a second, as a client at
 * that frame rate sends them (whole milliseconds, as the engine does), and
 * through the server's path (ClientThink_real: the command's time rounded up
 * to the step grid, a command that moves nothing skipped). Scenarios, for
 * both Olympics presets (VQ3 and CPM):
 *   jump      stand, hold jump: the first jump's height
 *   longjump  run forward 1 s, jump, hold forward: take-off to landing
 *   strafe    strafe-jump 3 s (forward + right, jump held, turning): top speed
 *   turn      the same with the view turning smoothly every command (the
 *             input itself then differs by frame rate: reported, not asserted
 *             equal)
 * Before (pmove_fixed 0, Quake Live's one slice per command) the marks
 * differ by frame rate; after (pmove_fixed 1, pmove_msec 8) they are
 * identical. Input changes fall on times every rate has a command at (the
 * long jump's take-off at 1000 ms), and the strafe's view turns once per
 * 8 ms step, so the input is the same for every rate step by step.
 *
 * Build (repository root):
 *   cc -DQAGAME -O2 -Icode/game tests/olympics_fixedstep_regression.c code/game/bg_pmove.c \
 *      code/game/bg_slidemove.c code/game/bg_misc.c code/qcommon/q_math.c code/qcommon/q_shared.c -lm \
 *      -o build/olympics-fixedstep-test
 */
#include "../code/qcommon/q_shared.h"
#include "../code/game/bg_public.h"
#include "../code/game/g_olympics_physics.h"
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

static int failures;

#define CHECK(name, cond)                                                                                              \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAILED %s\n", name);                                                                      \
            failures++;                                                                                                \
        } else {                                                                                                       \
            printf("ok %s\n", name);                                                                                   \
        }                                                                                                              \
    } while (0)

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

/* an Olympics preset's movement cvars, as the game's handlers set them */
static void ApplyPhysics(const char *name) {
    static const struct {
        const char *cvar;
        void (*setFloat)(float);
        void (*setInt)(int);
    } setters[] = {
        {"pmove_AirAccel", PM_SetAirAccel, NULL}, {"pmove_AirStopAccel", PM_SetAirStopAccel, NULL},
        {"pmove_AirControl", PM_SetAirControl, NULL},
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
        {"pmove_AutoHop", NULL, PM_SetAutoHop}, {"pmove_BunnyHop", NULL, PM_SetBunnyHop},
        {"pmove_WaterSwimScale", PM_SetWaterSwimScale, NULL}, {"pmove_WaterWadeScale", PM_SetWaterWadeScale, NULL},
    };
    const olyPhysics_t *phys = OLY_FindPhysics(name);
    const char *v;
    int i;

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
}

typedef enum { SC_JUMP, SC_LONGJUMP, SC_STRAFE, SC_TURN, SC_NUM } scenario_t;
static const char *const scNames[SC_NUM] = {"jump", "longjump", "strafe", "turn"};
static const char *const scUnits[SC_NUM] = {"u high", "u", "u/s", "u/s"};

/* the input a player gives at time t (ms) */
static void Input(scenario_t sc, int t, usercmd_t *cmd, const playerState_t *ps) {
    float yaw = 0;

    cmd->forwardmove = cmd->rightmove = cmd->upmove = 0;
    switch (sc) {
    case SC_JUMP:
        cmd->upmove = 127;
        break;
    case SC_LONGJUMP:
        cmd->forwardmove = 127;
        cmd->upmove = (t > 1000 && t <= 1200) ? 127 : 0;
        break;
    case SC_STRAFE:
    case SC_TURN:
        cmd->forwardmove = 127;
        cmd->rightmove = 127;
        cmd->upmove = t > 400 ? 127 : 0;
        /* turn left 60 degrees a second (into the strafe), the view turned
           once per 8 ms step (strafe) or at every command (turn) */
        yaw = (sc == SC_STRAFE ? (float)(((t + 7) / 8) * 8) : (float)t) * 0.06f;
        break;
    default:
        break;
    }
    cmd->angles[YAW] = ANGLE2SHORT(yaw) - ps->delta_angles[YAW];
    cmd->angles[PITCH] = 0 - ps->delta_angles[PITCH];
    cmd->weapon = WP_GAUNTLET;
}

/* the command times of a client at rate Hz: whole ms */
static int CmdTime(int rate, int k) {
    return (int)(((long long)k * 1000) / rate);
}

/* the state every 200 ms (a command time at every rate): origin and velocity */
#define NUM_CHECKS 16
static float checks[NUM_CHECKS][6];

/* runs a scenario at a command rate, as the server moves the player and
   measures it (after each command); the mark */
static float Run(const char *physics, scenario_t sc, int rate, int fixedMsec) {
    playerState_t ps;
    pmove_t pm;
    int k, t, end = sc == SC_JUMP ? 2000 : 3000;
    float peak = 0, best = 0, takeoffX = 0;
    int wasOnGround = 1, tookOff = 0;

    PM_SetFixedMsec(fixedMsec);
    memset(checks, 0, sizeof(checks));
    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    ps.origin[2] = 24.125f;
    ps.groundEntityNum = ENTITYNUM_WORLD;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    if (atof(OLY_PhysicsValue(OLY_FindPhysics(physics), "pmove_AirControl"))) {
        ps.pm_flags |= PMF_PROMODE;  /* as ClientSpawn sets it */
    }
    for (k = 1; (t = CmdTime(rate, k)) <= end; k++) {
        float h;

        memset(&pm, 0, sizeof(pm));
        pm.ps = &ps;
        Input(sc, t, &pm.cmd, &ps);
        /* the server: the command's time on the step grid; nothing to move, skipped */
        pm.cmd.serverTime = PM_FixedTime(t);
        if (pm.cmd.serverTime <= ps.commandTime) {
            continue;
        }
        pm.tracemask = MASK_PLAYERSOLID;
        pm.trace = FloorTrace;
        pm.pointcontents = FloorContents;
        Pmove(&pm);
        if (ps.commandTime % 200 == 0 && ps.commandTime / 200 < NUM_CHECKS) {
            VectorCopy(ps.origin, checks[ps.commandTime / 200]);
            VectorCopy(ps.velocity, checks[ps.commandTime / 200] + 3);
        }
        h = sqrt(ps.velocity[0] * ps.velocity[0] + ps.velocity[1] * ps.velocity[1]);
        switch (sc) {
        case SC_JUMP:
            if (tookOff < 2 && ps.origin[2] - 24.125f > peak) {
                peak = ps.origin[2] - 24.125f;
            }
            if (ps.groundEntityNum == ENTITYNUM_NONE) {
                tookOff = tookOff ? tookOff : 1;
            } else if (tookOff == 1) {
                tookOff = 2;
                best = peak;  /* the first jump's */
            }
            break;
        case SC_LONGJUMP:
            if (wasOnGround && ps.groundEntityNum == ENTITYNUM_NONE && !tookOff) {
                tookOff = 1;
                takeoffX = ps.origin[0];
            } else if (tookOff == 1 && ps.groundEntityNum != ENTITYNUM_NONE) {
                tookOff = 2;
                best = ps.origin[0] - takeoffX;
            }
            wasOnGround = ps.groundEntityNum != ENTITYNUM_NONE;
            break;
        default:
            if (h > best) {
                best = h;
            }
            break;
        }
    }
    return best;
}

static float RunPreset(const char *physics, scenario_t sc, int rate, int fixedMsec, float (*traj)[6]) {
    float mark;

    ApplyPhysics(physics);
    mark = Run(physics, sc, rate, fixedMsec);
    if (traj) {
        memcpy(traj, checks, sizeof(checks));
    }
    return mark;
}

static void TestGrid(void) {
    PM_SetFixedMsec(8);
    CHECK("grid: on it", PM_FixedTime(16) == 16 && PM_FixedTime(0) == 0);
    CHECK("grid: rounded up", PM_FixedTime(17) == 24 && PM_FixedTime(23) == 24 && PM_FixedTime(1) == 8);
    CHECK("grid: negative", PM_FixedTime(-3) == 0 && PM_FixedTime(-8) == -8);
    PM_SetFixedMsec(0);
    CHECK("grid: off", PM_FixedTime(17) == 17);
    PM_SetFixedMsec(500);
    CHECK("grid: capped at 66 ms", PM_FixedMsec() == 66);
    PM_SetFixedMsec(-4);
    CHECK("grid: negative is off", PM_FixedMsec() == 0);
}

/* A slow client's command covering several steps moves exactly as a fast
   client sending the same command at every step (jump held in the air: the
   variable path turned it into upmove 20 after the first slice). */
static void TestSlowEqualsFast(void) {
    playerState_t a, b;
    pmove_t pm;
    int t;

    ApplyPhysics("vq3");
    PM_SetFixedMsec(8);
    memset(&a, 0, sizeof(a));
    a.pm_type = PM_NORMAL;
    a.gravity = 800;
    a.speed = 320;
    a.origin[2] = 200;
    a.velocity[0] = 400;
    a.groundEntityNum = ENTITYNUM_NONE;
    a.stats[STAT_HEALTH] = 100;
    a.pm_flags |= PMF_JUMP_HELD;
    b = a;
    /* a: one command per 48 ms; b: one per 8 ms */
    for (t = 48; t <= 480; t += 48) {
        int s;

        memset(&pm, 0, sizeof(pm));
        pm.ps = &a;
        pm.cmd.serverTime = t;
        pm.cmd.forwardmove = 127;
        pm.cmd.rightmove = 127;
        pm.cmd.upmove = 127;
        pm.cmd.angles[YAW] = ANGLE2SHORT(20);
        pm.tracemask = MASK_PLAYERSOLID;
        pm.trace = FloorTrace;
        pm.pointcontents = FloorContents;
        Pmove(&pm);
        for (s = t - 40; s <= t; s += 8) {
            memset(&pm, 0, sizeof(pm));
            pm.ps = &b;
            pm.cmd.serverTime = s;
            pm.cmd.forwardmove = 127;
            pm.cmd.rightmove = 127;
            pm.cmd.upmove = 127;
            pm.cmd.angles[YAW] = ANGLE2SHORT(20);
            pm.tracemask = MASK_PLAYERSOLID;
            pm.trace = FloorTrace;
            pm.pointcontents = FloorContents;
            Pmove(&pm);
        }
    }
    CHECK("a 48 ms command moves as six 8 ms ones", a.commandTime == b.commandTime && VectorCompare(a.origin, b.origin) &&
                                                        VectorCompare(a.velocity, b.velocity));
}

static float Spread(const float *v, int from, int to) {
    float lo = v[from], hi = v[from];
    int i;

    for (i = from + 1; i <= to; i++) {
        lo = v[i] < lo ? v[i] : lo;
        hi = v[i] > hi ? v[i] : hi;
    }
    return hi > 0 ? (hi - lo) / hi : 0;
}

int main(void) {
    static const int rates[] = {60, 125, 250, 333};
    static const char *const presets[] = {"vq3", "cpm"};
    static float traj[2][SC_NUM][4][NUM_CHECKS][6];
    float before[2][SC_NUM][4], after[2][SC_NUM][4];
    int p, sc, r, differs = 0;

    TestGrid();
    TestSlowEqualsFast();

    printf("\nMarks as the server measures them (after each command):\n");
    printf("%-4s %-9s %-7s %12s %12s %12s %12s\n", "phys", "scenario", "steps", "60 fps", "125 fps", "250 fps",
           "333 fps");
    for (p = 0; p < 2; p++) {
        for (sc = 0; sc < SC_NUM; sc++) {
            for (r = 0; r < 4; r++) {
                before[p][sc][r] = RunPreset(presets[p], (scenario_t)sc, rates[r], 0, NULL);
                after[p][sc][r] = RunPreset(presets[p], (scenario_t)sc, rates[r], 8, traj[p][sc][r]);
            }
            printf("%-4s %-9s %-7s %12.3f %12.3f %12.3f %12.3f  %s (spread %.3f%%)\n", presets[p], scNames[sc],
                   "before", before[p][sc][0], before[p][sc][1], before[p][sc][2], before[p][sc][3], scUnits[sc],
                   100 * Spread(before[p][sc], 0, 3));
            printf("%-4s %-9s %-7s %12.3f %12.3f %12.3f %12.3f  %s (spread %.3f%%)\n", presets[p], scNames[sc],
                   "fixed 8", after[p][sc][0], after[p][sc][1], after[p][sc][2], after[p][sc][3], scUnits[sc],
                   100 * Spread(after[p][sc], 0, 3));
            for (r = 1; r < 4; r++) {
                differs |= before[p][sc][r] != before[p][sc][0];
            }
        }
    }
    printf("\n");
    CHECK("before: the frame rate changes marks", differs);
    for (p = 0; p < 2; p++) {
        for (sc = 0; sc < SC_NUM; sc++) {
            char name[128];
            int same = 1;

            /* the physics: the same input gives the same path at every rate.
               The jump and the long jump have the same input at every step at
               all four rates; the strafe at 125, 250 and 333 (60 fps skips
               some steps' view angle: it sends one command per 16-17 ms) */
            if (sc != SC_TURN) {
                int from = sc == SC_STRAFE ? 1 : 0;

                for (r = from + 1; r < 4; r++) {
                    same &= !memcmp(traj[p][sc][r], traj[p][sc][from], sizeof(traj[p][sc][r]));
                }
                snprintf(name, sizeof(name), "%s %s: the same path every 200 ms at %s fps", presets[p], scNames[sc],
                         from ? "125, 250 and 333" : "60, 125, 250 and 333");
                CHECK(name, same);
            }
            /* the marks: identical at 125, 250 and 333; at 60 the server
               measures after each 16-17 ms command, a step or two coarser */
            if (sc == SC_TURN) {
                snprintf(name, sizeof(name), "%s %s: within 0.1%% at 125, 250 and 333 fps (view sampled per command)",
                         presets[p], scNames[sc]);
                CHECK(name, Spread(after[p][sc], 1, 3) <= 0.001f);
                continue;
            }
            snprintf(name, sizeof(name), "%s %s: identical at 125, 250 and 333 fps with fixed steps", presets[p],
                     scNames[sc]);
            CHECK(name, after[p][sc][1] > 0 && Spread(after[p][sc], 1, 3) == 0);
            if (sc != SC_STRAFE) {
                snprintf(name, sizeof(name), "%s %s: within 0.05%% at 60 fps (measured per command)", presets[p],
                         scNames[sc]);
                CHECK(name, Spread(after[p][sc], 0, 3) <= 0.0005f);
            }
        }
    }
    if (failures) {
        fprintf(stderr, "%d FAILED\n", failures);
        return 1;
    }
    printf("OLYMPICS FIXED STEP OK\n");
    return 0;
}
