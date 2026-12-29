/*
 * O-44 slide simulator: the game's own player physics on an endless slick
 * floor (surfaceparm slick), to compare sliding with hopping under the
 * Olympics presets. Built from jumpsim.c's world and preset code (the part
 * of this file above main() is copied from it).
 *
 *   slidesim <physics> <slide|hop|w|wturn> [seconds [slick accel [up to speed]]]
 *
 * physics: vq3 or cpm. The bot starts at 320 u/s and each 8 ms command
 * picks the keys and view angle that most increase its horizontal speed:
 * "slide" never jumps (strafing on the slick ground), "hop" holds jump
 * (every landing jumps again; CPM's air accel and air control apply in the
 * air). "w" holds forward alone, looking along its velocity (no strafing);
 * "wturn" holds forward alone and turns the mouse the best way each command.
 * O-44b: slick accel and up to speed are pmove_SlickAccel and
 * pmove_SlickAccelSpeed (default 0 and 0: Quake Live's slick, accel 1).
 * Prints the speed and the distance run each second up to 5 s, then each 5 s.
 *
 * Build (repository root):
 *   cc -DQAGAME -O2 -Icode/game misc/olympics/stadium/slidesim.c code/game/bg_pmove.c code/game/bg_slidemove.c \
 *      code/game/bg_misc.c code/qcommon/q_math.c code/qcommon/q_shared.c -lm -o build/slidesim
 *
 * --- from jumpsim.c:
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
        tr->surfaceFlags = SURF_SLICK;  /* slidesim: the whole floor is slick */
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
    const char *physics = argc > 1 ? argv[1] : "vq3";
    const char *mode = argc > 2 ? argv[2] : "slide";
    int hop = !strcmp(mode, "hop");
    int wOnly = !strcmp(mode, "w") || !strcmp(mode, "wturn");
    int wStraight = !strcmp(mode, "w");
    int seconds = argc > 3 ? atoi(argv[3]) : 20;
    playerState_t ps;
    float dist = 0;
    int t, k;

    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    ps.origin[2] = 24.125f;
    ps.velocity[0] = 320;
    ps.groundEntityNum = ENTITYNUM_WORLD;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    ps.commandTime = 1000;
    if (!ApplyPhysics(physics, &ps) || !Q_stricmp(physics, "ql")) {
        fprintf(stderr, "unknown physics %s (vq3 or cpm)\n", physics);
        return 1;
    }
    if (!hop) {
        PM_SetAutoHop(0);
    }
    PM_SetSlickAccel(argc > 4 ? atof(argv[4]) : 0);
    PM_SetSlickAccelSpeed(argc > 5 ? atof(argv[5]) : 0);
    for (t = 1; t <= 125 * seconds; t++) {
        float heading = atan2(ps.velocity[1], ps.velocity[0]) * 180 / M_PI;
        float bestYaw = heading, best = -1, d;
        int bestK = 0;
        vec3_t before;

        for (k = 0; k < (wOnly ? 1 : 5); k++) {
            for (d = wStraight ? 0 : -100; d <= (wStraight ? 0 : 100); d += 0.25f) {
                playerState_t trial = ps;

                Step(&trial, keys[k][0], keys[k][1], hop ? 127 : 0, heading + d, 8);
                if (HSpeed(&trial) > best) {
                    best = HSpeed(&trial);
                    bestK = k;
                    bestYaw = heading + d;
                }
            }
        }
        VectorCopy(ps.origin, before);
        Step(&ps, keys[bestK][0], keys[bestK][1], hop ? 127 : 0, bestYaw, 8);
        dist += sqrt((ps.origin[0] - before[0]) * (ps.origin[0] - before[0]) +
                     (ps.origin[1] - before[1]) * (ps.origin[1] - before[1]));
        if (t % (125 * 5) == 0 || (t <= 125 * 5 && t % 125 == 0)) {
            printf("%s %s %2d s: %6.0f u/s, %7.0f u\n", physics, mode, t / 125, HSpeed(&ps), dist);
        }
    }
    return 0;
}
