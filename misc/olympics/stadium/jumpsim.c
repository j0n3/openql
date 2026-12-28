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

static float HSpeed(const playerState_t *ps) {
    return sqrt(ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1]);
}

int main(int argc, char **argv) {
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
