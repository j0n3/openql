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
 * O-55: "pipe" runs the skate halfpipe instead (PipeMain below): a world of
 * brushes traced as the engine does, not the endless floor.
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


/*
 * O-55: the halfpipe world, brushes as q3map2 would give them (each a convex
 * polygon of the pipe's cross-section, x across and z up, swept along the
 * pipe's axis, +y and down at PIPE_SLOPE), traced as the engine's
 * CM_TraceThroughBrush does (axial bevels added, no edge bevels).
 */
#define SURFACE_CLIP_EPSILON 0.125f  /* cm_local.h */
#define PIPE_MAX_BRUSHES 256
#define PIPE_MAX_SIDES 20
typedef struct {
    int numSides;
    vec3_t normal[PIPE_MAX_SIDES];
    float dist[PIPE_MAX_SIDES];
    int surfaceFlags[PIPE_MAX_SIDES];
    int contents;
    float lo[3], hi[3];
} simBrush_t;
static simBrush_t pipeBrushes[PIPE_MAX_BRUSHES];
static int numPipeBrushes;
static int pipeWorld;      /* 1: the halfpipe, 0: the endless flat floor */
static float pipeSlope;    /* z drop per unit of y */
static float pipeHalf;     /* x of the vertical walls (inner faces) */
static float pipeTop;      /* the coping's height above the floor */

/* a convex polygon (x, z), anticlockwise seen from -y, swept along y from y0 to y1 */
static void PipeBrush(const float (*poly)[2], int n, float y0, float y1, int flags, int contents) {
    simBrush_t *b = &pipeBrushes[numPipeBrushes++];
    vec3_t d = {0, 1, -pipeSlope};
    float lo[3] = {1e9, y0, 1e9}, hi[3] = {-1e9, y1, -1e9};
    int i;

    b->numSides = 0;
    b->contents = contents;
    for (i = 0; i < n; i++) {
        const float *p = poly[i], *q = poly[(i + 1) % n];
        vec3_t e = {q[0] - p[0], 0, q[1] - p[1]}, nrm, pt = {p[0], 0, p[1]};

        CrossProduct(d, e, nrm);  /* outward for an anticlockwise polygon seen from -y */
        VectorNormalize(nrm);
        VectorCopy(nrm, b->normal[b->numSides]);
        b->dist[b->numSides] = DotProduct(nrm, pt);
        b->surfaceFlags[b->numSides] = flags;
        b->numSides++;
        if (p[0] < lo[0]) lo[0] = p[0];
        if (p[0] > hi[0]) hi[0] = p[0];
        if (p[1] < lo[2]) lo[2] = p[1];
        if (p[1] > hi[2]) hi[2] = p[1];
    }
    lo[2] -= pipeSlope * y1;
    hi[2] -= pipeSlope * y0;
    VectorCopy(lo, b->lo);
    VectorCopy(hi, b->hi);
    /* the end caps, and the bevels q3map2 adds (AddBrushBevels): the axial
     * planes and those of each axis crossed with the sweep, each tangent to
     * the brush (through its farthest vertex) */
    {
        vec3_t cand[8] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        vec3_t axis;
        int c, nc = 3, sign, v;

        for (i = 0; i < 3; i += 2) {
            VectorClear(axis);
            axis[i] = 1;
            CrossProduct(axis, d, cand[nc]);
            VectorNormalize(cand[nc]);
            nc++;
        }
        for (c = 0; c < nc; c++) {
            for (sign = -1; sign <= 1; sign += 2) {
                vec3_t nrm;
                float best = -1e30f;
                int k = b->numSides;

                VectorScale(cand[c], sign, nrm);
                for (v = 0; v < 2 * n; v++) {
                    float y = v < n ? y0 : y1;
                    vec3_t pt = {poly[v % n][0], y, poly[v % n][1] - pipeSlope * y};

                    if (DotProduct(nrm, pt) > best) best = DotProduct(nrm, pt);
                }
                VectorCopy(nrm, b->normal[k]);
                b->dist[k] = best;
                b->surfaceFlags[k] = flags;
                b->numSides++;
            }
        }
    }
}

/* the floor's height under a point of the axis at y */
static float PipeFloor(float y) {
    return -pipeSlope * y;
}

/* the pipe: flat bottom 2f wide, then on each side n flat strips c long, the
 * k-th at k * 90 / (n + 1) degrees (so every crease, the wall's too, is the
 * same angle: Q3's slide move takes two planes less than 8.1 degrees apart,
 * dot above 0.99, for one and sticks in such a crease), a vertical wall up to
 * top over the floor (all slick), playerclip above to 4096 */
static void BuildPipe(float f, float c, int n, float top, float slope) {
    float y0 = -1000, y1 = 40000, t = 32, step = M_PI / 2 / (n + 1);
    float px[16], pz[16], qx[16], qz[16];
    int side, i;

    numPipeBrushes = 0;
    pipeSlope = slope;
    px[0] = f;
    pz[0] = 0;
    for (i = 1; i <= n; i++) {
        px[i] = px[i - 1] + c * cos(i * step);
        pz[i] = pz[i - 1] + c * sin(i * step);
    }
    for (i = 1; i <= n; i++) {
        px[i] = floor(px[i] + 0.5f);  /* the map's vertices are whole units (halfpipe.py) */
        pz[i] = floor(pz[i] + 0.5f);
    }
    for (i = 0; i <= n; i++) {
        /* outward along the bisector of the faces meeting there, so neighbours share their side plane */
        float a = (i + 0.5f) * step, k = t / cos(step / 2);

        qx[i] = px[i] + k * sin(a);
        qz[i] = pz[i] - k * cos(a);
    }
    pipeHalf = px[n];
    pipeTop = top;
    {
        const float poly[4][2] = {{-f, -t}, {f, -t}, {f, 0}, {-f, 0}};
        PipeBrush(poly, 4, y0, y1, SURF_SLICK, CONTENTS_SOLID);
    }
    for (side = -1; side <= 1; side += 2) {
        for (i = 0; i < n; i++) {
            float poly[4][2];

            /* anticlockwise seen from -y (x right, z up) */
            if (side > 0) {
                poly[0][0] = px[i]; poly[0][1] = pz[i];
                poly[1][0] = qx[i]; poly[1][1] = qz[i];
                poly[2][0] = qx[i + 1]; poly[2][1] = qz[i + 1];
                poly[3][0] = px[i + 1]; poly[3][1] = pz[i + 1];
            } else {
                poly[0][0] = -px[i + 1]; poly[0][1] = pz[i + 1];
                poly[1][0] = -qx[i + 1]; poly[1][1] = qz[i + 1];
                poly[2][0] = -qx[i]; poly[2][1] = qz[i];
                poly[3][0] = -px[i]; poly[3][1] = pz[i];
            }
            PipeBrush((const float (*)[2])poly, 4, y0, y1, SURF_SLICK, CONTENTS_SOLID);
        }
        {
            float x0 = side > 0 ? px[n] : -(px[n] + t), x1 = side > 0 ? px[n] + t : -px[n];
            const float wall[4][2] = {{x0, pz[n] - t}, {x1, pz[n] - t}, {x1, top}, {x0, top}};
            const float clip[4][2] = {{x0, top}, {x1, top}, {x1, 4096}, {x0, 4096}};

            PipeBrush(wall, 4, y0, y1, SURF_SLICK, CONTENTS_SOLID);
            PipeBrush(clip, 4, y0, y1, 0, CONTENTS_PLAYERCLIP);
        }
    }
    printf("pipe: half width %.0f, curve top %.0f, walkable up to strip %d\n", px[n], pz[n],
           (int)(acos(0.7f) / step));
}

static void PipeTrace(trace_t *tr, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                      int pass, int mask) {
    vec3_t offsets[8], zero = {0, 0, 0};
    int b, i;

    (void)pass;
    (void)mask;
    if (!mins) mins = zero;
    if (!maxs) maxs = zero;
    for (i = 0; i < 8; i++) {
        offsets[i][0] = (i & 1) ? maxs[0] : mins[0];
        offsets[i][1] = (i & 2) ? maxs[1] : mins[1];
        offsets[i][2] = (i & 4) ? maxs[2] : mins[2];
    }
    memset(tr, 0, sizeof(*tr));
    tr->fraction = 1.0f;
    tr->entityNum = ENTITYNUM_NONE;
    for (b = 0; b < numPipeBrushes; b++) {
        const simBrush_t *br = &pipeBrushes[b];
        float enterFrac = -1, leaveFrac = 1, f;
        int clip = -1, getout = 0, startout = 0, out = 0, j;

        for (j = 0; j < 3; j += 2) {  /* x and z: the brushes run the pipe's length */
            float a = (start[j] < end[j] ? start[j] : end[j]) + mins[j] - 1;
            float c = (start[j] > end[j] ? start[j] : end[j]) + maxs[j] + 1;

            if (c < br->lo[j] || a > br->hi[j]) out = 1;
        }
        if (out) continue;

        for (i = 0; i < br->numSides; i++) {
            const float *nrm = br->normal[i];
            int sign = (nrm[0] < 0) | ((nrm[1] < 0) << 1) | ((nrm[2] < 0) << 2);
            float dist = br->dist[i] - DotProduct(offsets[sign], nrm);
            float d1 = DotProduct(start, nrm) - dist, d2 = DotProduct(end, nrm) - dist;

            if (d2 > 0) getout = 1;
            if (d1 > 0) startout = 1;
            if (d1 > 0 && (d2 >= SURFACE_CLIP_EPSILON || d2 >= d1)) {
                out = 1;
                break;
            }
            if (d1 <= 0 && d2 <= 0) continue;
            if (d1 > d2) {
                f = (d1 - SURFACE_CLIP_EPSILON) / (d1 - d2);
                if (f < 0) f = 0;
                if (f > enterFrac) {
                    enterFrac = f;
                    clip = i;
                }
            } else {
                f = (d1 + SURFACE_CLIP_EPSILON) / (d1 - d2);
                if (f > 1) f = 1;
                if (f < leaveFrac) leaveFrac = f;
            }
        }
        if (out) continue;
        if (!startout) {
            tr->startsolid = qtrue;
            if (!getout) {
                tr->allsolid = qtrue;
                tr->fraction = 0;
                tr->contents = br->contents;
            }
            continue;
        }
        if (enterFrac < leaveFrac && enterFrac > -1 && enterFrac < tr->fraction) {
            tr->fraction = enterFrac < 0 ? 0 : enterFrac;
            VectorCopy(br->normal[clip], tr->plane.normal);
            tr->plane.dist = br->dist[clip];
            tr->surfaceFlags = br->surfaceFlags[clip];
            tr->contents = br->contents;
            tr->entityNum = ENTITYNUM_WORLD;
        }
    }
    for (i = 0; i < 3; i++) {
        tr->endpos[i] = start[i] + tr->fraction * (end[i] - start[i]);
    }
}

static int PipeContents(const vec3_t p, int pass) {
    trace_t tr;

    PipeTrace(&tr, p, NULL, NULL, p, pass, MASK_PLAYERSOLID);
    return tr.startsolid ? CONTENTS_SOLID : 0;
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
    pm.trace = pipeWorld ? PipeTrace : FloorTrace;
    pm.pointcontents = pipeWorld ? PipeContents : FloorContents;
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

/* the across energy per unit mass: what can still become height (the speed
 * along the pipe cannot), with h the feet's height above the local floor */
static float PipeEnergy(const playerState_t *ps) {
    float h = ps->origin[2] - 24 - PipeFloor(ps->origin[1]);

    return 0.5f * (ps->velocity[0] * ps->velocity[0] + ps->velocity[2] * ps->velocity[2]) + ps->gravity * h;
}

/*
 * O-55: slidesim <vq3|cpm> pipe [seconds [accel [up to speed [f c n top slope vy]]]]
 * The halfpipe (BuildPipe; defaults: venues/halfpipe.py's, accel 4 up to
 * 2000 as the event's round sets): flat bottom 2f wide, n strips c long a
 * side, vertical walls up to top over the floor, all slick, playerclip
 * above; the axis goes down slope (z per y). The player crosses the start
 * line on the floor's middle at 320 u/s, PIPESTART degrees (default 45) off
 * the axis. PIPEPOLICY picks who drives, each 8 ms command:
 *   bot (default)  the game's pilot (OLY_BotHalfpipe), deciding every third
 *                  command as at sv_fps 40: on walkable ground it slide-strafes
 *                  at the slide lap's angle (up to PIPECAP, default 2000 u/s),
 *                  turning toward the wall ahead and vy down the pipe; in the
 *                  air and on the steep wall no keys.
 *   best           the keys and view angle that most raise the across energy
 *                  (PipeEnergy), less a cost for sliding down the pipe slower
 *                  than vy; no keys in the air (pushing off a wall in the air
 *                  throws you across the pipe: it scores less).
 *   bestair        as best, keys in the air too.
 *   none           no keys at all.
 * Prints, each second: the speed, how far down the pipe, the across speed,
 * the height reached in that second and the best so far, how far it went
 * back uphill, the time in the air; and at the finish line (PIPELEN,
 * default 6400 u down the pipe) the time, best height and top speed.
 */
static int PipeMain(const char *physics, int argc, char **argv) {
    static const int keys[][2] = {{127, 0}, {127, 127}, {127, -127}, {0, 127}, {0, -127}};
    int seconds = argc > 3 ? atoi(argv[3]) : 60;
    float f = argc > 6 ? atof(argv[6]) : 384, r = argc > 7 ? atof(argv[7]) : 128;
    int n = argc > 8 ? atoi(argv[8]) : 9;
    float top = argc > 9 ? atof(argv[9]) : 1280, slope = argc > 10 ? atof(argv[10]) : 0.06f;
    float vyWant = argc > 11 ? atof(argv[11]) : 200;
    float length = getenv("PIPELEN") ? atof(getenv("PIPELEN")) : 6400;  /* the finish line, down the pipe */
    int botKeys = 0;
    float botYaw = 90, botCap = getenv("PIPECAP") ? atof(getenv("PIPECAP")) : 2000;
    const char *policy = getenv("PIPEPOLICY") ? getenv("PIPEPOLICY") : "bot";
    int airPolicy = !strcmp(policy, "best") ? 0 : !strcmp(policy, "bestair") ? 1 : !strcmp(policy, "none") ? 4 : 3;
    float peak = 0, secPeak = 0, uphill = 0, airTime = 0, maxH = 0;
    playerState_t ps;
    int t, k;

    pipeWorld = 1;
    BuildPipe(f, r, n, top, slope);
    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    ps.origin[2] = 24.125f + PipeFloor(0) + 2;
    {
        /* across the start line at this angle off the pipe's axis (the start box has grip) */
        float a = DEG2RAD(getenv("PIPESTART") ? atof(getenv("PIPESTART")) : 45);

        ps.velocity[0] = 320 * sin(a);
        ps.velocity[1] = 320 * cos(a);
    }
    ps.groundEntityNum = ENTITYNUM_NONE;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    ps.commandTime = 1000;
    if (!ApplyPhysics(physics, &ps) || !Q_stricmp(physics, "ql")) {
        fprintf(stderr, "unknown physics %s (vq3 or cpm)\n", physics);
        return 1;
    }
    PM_SetAutoHop(0);
    PM_SetSlickAccel(argc > 4 ? atof(argv[4]) : 4);
    PM_SetSlickAccelSpeed(argc > 5 ? atof(argv[5]) : 2000);
    printf("pipe: flat %g, %d strips %g long, wall to %g, slope %g, drift %g\n", 2 * f, n, r, top, slope,
           vyWant);
    for (t = 1; t <= 125 * seconds; t++) {
        float heading = atan2(ps.velocity[1], ps.velocity[0]) * 180 / M_PI;
        float bestYaw = heading, best = -1e30f, d, h, before;
        int bestK = 0, air = ps.groundEntityNum == ENTITYNUM_NONE;

        if (HSpeed(&ps) < 1) {
            heading = 90;
        }
        if (airPolicy == 4) {
            /* no keys at all: the slope and the start's speed only */
            before = ps.origin[1];
            Step(&ps, 0, 0, 0, heading, 8);
            goto stepped;
        }
        if (airPolicy == 3) {
            /* the game's pilot (OLY_BotHalfpipe), deciding every third command (sv_fps 40):
             * on walkable ground it slide-strafes, wishing at the slide lap's strafe angle off its
             * velocity, turning toward the wall it is heading for (and a little down the pipe);
             * in the air, on a steep strip or up the wall, no keys */
            if (t % 3 == 1) {
                botKeys = 0;
                botYaw = heading;
                if (!air) {
                    float hs = HSpeed(&ps), along = ps.speed * 0.94f, ang, want, err;
                    float side = ps.velocity[0] >= 0 ? 1 : -1;

                    if (fabs(ps.velocity[0]) < 50) {
                        side = ps.origin[0] > 0 ? -1 : 1;  /* slow: head for the far wall */
                    }
                    want = atan2(vyWant, side * 1000) * 180 / M_PI;
                    ang = hs >= botCap + 50 ? 100 : hs >= botCap ? 90 : hs <= along ? 0 : acos(along / hs) * 180 / M_PI;
                    err = AngleNormalize180(want - heading);
                    botYaw = heading + (err >= 0 ? 1 : -1) * ang;
                    botKeys = 127;
                }
            }
            before = ps.origin[1];
            Step(&ps, botKeys, 0, 0, botYaw, 8);
            goto stepped;
        }
        for (k = 0; k < (air && airPolicy == 0 ? 1 : 5); k++) {
            for (d = -150; d <= 150; d += 2) {
                playerState_t trial = ps;
                float e, lag;

                Step(&trial, air && airPolicy == 0 ? 0 : keys[k][0], air && airPolicy == 0 ? 0 : keys[k][1], 0,
                     heading + d, 8);
                lag = vyWant - trial.velocity[1];
                e = PipeEnergy(&trial) - (lag > 0 ? 0.5f * lag * lag : 0);
                if (e > best) {
                    best = e;
                    bestK = k;
                    bestYaw = heading + d;
                }
            }
        }
        before = ps.origin[1];
        if (air && airPolicy == 0) {
            Step(&ps, 0, 0, 0, bestYaw, 8);
        } else {
            Step(&ps, keys[bestK][0], keys[bestK][1], 0, bestYaw, 8);
        }
    stepped:
        if (ps.origin[1] < before) {
            uphill += before - ps.origin[1];
        }
        if (ps.groundEntityNum == ENTITYNUM_NONE) {
            airTime += 0.008f;
        }
        h = ps.origin[2] - 24 - PipeFloor(ps.origin[1]);
        if (h > secPeak) secPeak = h;
        if (h > peak) peak = h;
        if (HSpeed(&ps) > maxH) maxH = HSpeed(&ps);
        if (ps.origin[1] >= length) {
            printf("%s finish: %.1f s, best %.0f u (%.2f m), uphill %.0f u, score %.2f m, top speed %.0f u/s\n",
                   physics, t / 125.0f, peak, peak / 32, uphill, (peak - uphill) / 32, maxH);
            return 0;
        }
        if (t % 125 == 0) {
            printf("%s %2d s: %5.0f u/s, down %6.0f, across %5.0f, x %6.0f, height %5.0f (best %5.0f), "
                   "uphill %4.0f, air %4.1f s\n",
                   physics, t / 125, VectorLength(ps.velocity), ps.origin[1],
                   sqrt(ps.velocity[0] * ps.velocity[0] + ps.velocity[2] * ps.velocity[2]), ps.origin[0], secPeak,
                   peak, uphill, airTime);
            secPeak = 0;
        }
    }
    return 0;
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

    if (!strcmp(mode, "pipe")) {
        return PipeMain(physics, argc, argv);
    }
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
