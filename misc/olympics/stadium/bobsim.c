/*
 * O-57 bobsleigh simulator: the game's own player physics (bg_pmove.c) down
 * the bobsleigh's real brushes, with the event's rules: the start box, the
 * checkpoints in order, lava back to the last checkpoint, the finish line.
 *
 *   python3 misc/olympics/stadium/bobsim_world.py build/bobsim_world.txt
 *   bobsim <world.txt> <vq3|cpm> <pilot> [cap] [-v]
 *   bobsim <world.txt> vq3 probe      the player's box swept along the centre line: anything in the way
 *
 * Pilots (all start standing in the box and push off holding forward):
 *   bot     the game's bot (OLY_PathAim, OLY_BobWishYaw in g_olympics_marks.h):
 *           strafes up to cap (default 1100 u/s, the game's), then only steers
 *   strafe  the same, strafing at every speed (cap 100000): a skilled line
 *   steer   the bot's steering alone (forward and a strafe key to push across
 *           its slide toward the line), never strafing for speed: a player
 *           with no strafing skill. (Holding forward alone steers almost
 *           nothing on ice: past the wish speed a wish within about 75
 *           degrees of the slide adds nothing.)
 *   none    holds forward over the start line, then no keys at all: gravity
 *           and the chute alone
 * Prints the time from the start line to the finish, falls into the lava,
 * missed checkpoints, the top speed, and how often (and how high) the
 * player's feet went over the walls' rims, where only the playerclip holds
 * them. -v prints the run every half second.
 *
 * The world is the brushes the player collides with (solid and playerclip;
 * lava for the water level), each as its planes plus the six axial ones of
 * its bounds and the edge bevels q3map2 adds, traced as
 * cm_trace.c traces a box through a brush.
 *
 * Build (repository root):
 *   cc -DQAGAME -O2 -Icode/game misc/olympics/stadium/bobsim.c code/game/bg_pmove.c code/game/bg_slidemove.c \
 *      code/game/bg_misc.c code/qcommon/q_math.c code/qcommon/q_shared.c -lm -o build/bobsim
 */
#include "../../../code/game/g_local.h"
#include "../../../code/game/g_olympics_marks.h"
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

#define MAX_BRUSHES 16384
#define MAX_SECS 2048
#define CLIP_EPS 0.125f

typedef struct {
    float n[3], d;
    int slick;
} plane_t;

typedef struct {
    int contents;  /* CONTENTS_SOLID, CONTENTS_PLAYERCLIP, CONTENTS_LAVA */
    int np;
    plane_t p[64];
    float mins[3], maxs[3];
} brush_t;

static brush_t brushes[MAX_BRUSHES];
static int numBrushes;
static int lastHit = -1;  /* the brush the last trace stopped on */
static float secs[MAX_SECS][9];  /* s x y z yaw bank rim-left rim-right tube */
static int numSecs;
static olyGate_t gates[OLYS_MAX_GATES];
static int numGates;
static float path[OLYS_MAX_PATH][3];
static int numPath;
static float startPt[4], markPt[4], width;

/* a plane on the brush unless it has one like it */
static void AddBevel(brush_t *b, const float *n, float d) {
    int i;

    for (i = 0; i < b->np; i++) {
        if (DotProduct(b->p[i].n, n) > 0.9999f && fabs(b->p[i].d - d) < 0.01f) {
            return;
        }
    }
    if (b->np >= 64) {
        return;
    }
    VectorCopy(n, b->p[b->np].n);
    b->p[b->np].d = d;
    b->p[b->np].slick = 0;
    b->np++;
}

/* The brush's corners (every point on three of its planes inside the
   rest), its bounds, and the bevels q3map2 adds to every brush for box
   traces: the six axial planes of its bounds, and for each edge and axis the
   plane through the edge parallel to the axis when the whole brush is on one
   side of it (AddBrushBevels). Without the edge bevels a box catches on
   corners that are not there. */
static void Bounds(brush_t *b) {
    float verts[256][3];
    int on[256][3], nv = 0, real = b->np;
    int i, j, k, l;

    for (i = 0; i < real; i++) {
        for (j = i + 1; j < real; j++) {
            for (k = j + 1; k < real; k++) {
                const float *a = b->p[i].n, *c = b->p[j].n, *e = b->p[k].n;
                vec3_t bc, ca, ab, pt;
                float det;

                CrossProduct(c, e, bc);
                det = DotProduct(a, bc);
                if (fabs(det) < 1e-6) {
                    continue;
                }
                CrossProduct(e, a, ca);
                CrossProduct(a, c, ab);
                for (l = 0; l < 3; l++) {
                    pt[l] = (b->p[i].d * bc[l] + b->p[j].d * ca[l] + b->p[k].d * ab[l]) / det;
                }
                for (l = 0; l < real; l++) {
                    if (DotProduct(pt, b->p[l].n) - b->p[l].d > 0.05f) {
                        break;
                    }
                }
                if (l < real || nv >= 256) {
                    continue;
                }
                VectorCopy(pt, verts[nv]);
                on[nv][0] = i, on[nv][1] = j, on[nv][2] = k;
                nv++;
            }
        }
    }
    for (i = 0; i < nv; i++) {
        for (l = 0; l < 3; l++) {
            if (!i || verts[i][l] < b->mins[l]) {
                b->mins[l] = verts[i][l];
            }
            if (!i || verts[i][l] > b->maxs[l]) {
                b->maxs[l] = verts[i][l];
            }
        }
    }
    if (!nv) {
        return;
    }
    for (l = 0; l < 3; l++) {
        vec3_t n = {0, 0, 0};

        n[l] = 1;
        AddBevel(b, n, b->maxs[l]);
        n[l] = -1;
        AddBevel(b, n, -b->mins[l]);
    }
    /* edges: two corners sharing two planes */
    for (i = 0; i < nv; i++) {
        for (j = i + 1; j < nv; j++) {
            int shared = 0, x, y;
            vec3_t edge;

            for (x = 0; x < 3; x++) {
                for (y = 0; y < 3; y++) {
                    shared += on[i][x] == on[j][y];
                }
            }
            VectorSubtract(verts[j], verts[i], edge);
            if (shared < 2 || VectorLength(edge) < 0.5f) {
                continue;
            }
            for (l = 0; l < 3; l++) {
                vec3_t axis = {0, 0, 0}, n;
                int side;

                axis[l] = 1;
                CrossProduct(edge, axis, n);
                if (VectorNormalize(n) < 1e-4f) {
                    continue;
                }
                for (side = 0; side < 2; side++) {
                    float d = DotProduct(verts[i], n);

                    for (k = 0; k < nv; k++) {
                        if (DotProduct(verts[k], n) - d > 0.1f) {
                            break;
                        }
                    }
                    if (k == nv) {
                        AddBevel(b, n, d);
                    }
                    VectorNegate(n, n);
                }
            }
        }
    }
}

static void Load(const char *file) {
    FILE *f = fopen(file, "r");
    char line[512], kind[32];

    if (!f) {
        fprintf(stderr, "no world %s\n", file);
        exit(1);
    }
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "brush ", 6)) {
            brush_t *b = &brushes[numBrushes++];
            int i;

            sscanf(line, "brush %31s %d", kind, &b->np);
            b->contents = !strcmp(kind, "clip") ? CONTENTS_PLAYERCLIP
                          : !strcmp(kind, "lava") ? CONTENTS_LAVA : CONTENTS_SOLID;
            for (i = 0; i < b->np; i++) {
                plane_t *p = &b->p[i];

                if (!fgets(line, sizeof(line), f) ||
                    sscanf(line, "%f %f %f %f %d", &p->n[0], &p->n[1], &p->n[2], &p->d, &p->slick) != 5) {
                    fprintf(stderr, "bad plane\n");
                    exit(1);
                }
            }
            Bounds(b);
        } else if (!strncmp(line, "start ", 6)) {
            sscanf(line + 6, "%f %f %f %f", &startPt[0], &startPt[1], &startPt[2], &startPt[3]);
        } else if (!strncmp(line, "mark ", 5)) {
            sscanf(line + 5, "%f %f %f %f", &markPt[0], &markPt[1], &markPt[2], &markPt[3]);
        } else if (!strncmp(line, "width ", 6)) {
            width = atof(line + 6);
        } else if (!strncmp(line, "gate ", 5) && numGates < OLYS_MAX_GATES) {
            olyGate_t *g = &gates[numGates++];

            sscanf(line + 5, "%f %f %f %f %f %f", &g->origin[0], &g->origin[1], &g->origin[2], &g->yaw, &g->width,
                   &g->height);
        } else if (!strncmp(line, "path ", 5) && numPath < OLYS_MAX_PATH) {
            sscanf(line + 5, "%f %f %f", &path[numPath][0], &path[numPath][1], &path[numPath][2]);
            numPath++;
        } else if (!strncmp(line, "sec ", 4) && numSecs < MAX_SECS) {
            float *s = secs[numSecs++];

            sscanf(line + 4, "%f %f %f %f %f %f %f %f %f", &s[0], &s[1], &s[2], &s[3], &s[4], &s[5], &s[6], &s[7], &s[8]);
        }
    }
    fclose(f);
}

static void TraceBrush(trace_t *tr, const brush_t *b, const vec3_t start, const vec3_t end, const vec3_t mins,
                       const vec3_t maxs) {
    float enterFrac = -1, leaveFrac = 1;
    const plane_t *clip = NULL;
    int startout = 0, getout = 0, i, l;

    for (i = 0; i < b->np; i++) {
        const plane_t *p = &b->p[i];
        vec3_t off;
        float dist, d1, d2, f;

        for (l = 0; l < 3; l++) {
            off[l] = p->n[l] < 0 ? maxs[l] : mins[l];
        }
        dist = p->d - DotProduct(off, p->n);
        d1 = DotProduct(start, p->n) - dist;
        d2 = DotProduct(end, p->n) - dist;
        if (d2 > 0) {
            getout = 1;
        }
        if (d1 > 0) {
            startout = 1;
        }
        if (d1 > 0 && (d2 >= CLIP_EPS || d2 >= d1)) {
            return;
        }
        if (d1 <= 0 && d2 <= 0) {
            continue;
        }
        if (d1 > d2) {
            f = (d1 - CLIP_EPS) / (d1 - d2);
            if (f < 0) {
                f = 0;
            }
            if (f > enterFrac) {
                enterFrac = f;
                clip = p;
            }
        } else {
            f = (d1 + CLIP_EPS) / (d1 - d2);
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
        }
        tr->contents = b->contents;
        return;
    }
    if (enterFrac < leaveFrac && enterFrac > -1 && enterFrac < tr->fraction && clip) {
        tr->fraction = enterFrac < 0 ? 0 : enterFrac;
        VectorCopy(clip->n, tr->plane.normal);
        tr->plane.dist = clip->d;
        tr->surfaceFlags = clip->slick ? SURF_SLICK : 0;
        tr->contents = b->contents;
        lastHit = (int)(b - brushes);
    }
}

static void Trace(trace_t *tr, const vec3_t start, const vec3_t mins_, const vec3_t maxs_, const vec3_t end, int pass,
                  int mask) {
    static const vec3_t zero = {0, 0, 0};
    const float *mins = mins_ ? mins_ : zero, *maxs = maxs_ ? maxs_ : zero;
    float lo[3], hi[3];
    int i, l;

    (void)pass;
    memset(tr, 0, sizeof(*tr));
    tr->fraction = 1;
    tr->entityNum = ENTITYNUM_NONE;
    for (l = 0; l < 3; l++) {
        lo[l] = (start[l] < end[l] ? start[l] : end[l]) + mins[l] - 1;
        hi[l] = (start[l] > end[l] ? start[l] : end[l]) + maxs[l] + 1;
    }
    for (i = 0; i < numBrushes; i++) {
        const brush_t *b = &brushes[i];

        if (!(b->contents & mask)) {
            continue;
        }
        if (b->mins[0] > hi[0] || b->maxs[0] < lo[0] || b->mins[1] > hi[1] || b->maxs[1] < lo[1] ||
            b->mins[2] > hi[2] || b->maxs[2] < lo[2]) {
            continue;
        }
        TraceBrush(tr, b, start, end, mins, maxs);
        if (tr->allsolid) {
            break;
        }
    }
    if (tr->fraction < 1 || tr->startsolid) {
        tr->entityNum = ENTITYNUM_WORLD;
    }
    for (l = 0; l < 3; l++) {
        tr->endpos[l] = start[l] + tr->fraction * (end[l] - start[l]);
    }
}

static int PointContents(const vec3_t p, int pass) {
    int i, l, c = 0;

    (void)pass;
    for (i = 0; i < numBrushes; i++) {
        const brush_t *b = &brushes[i];

        if (p[0] < b->mins[0] || p[0] > b->maxs[0] || p[1] < b->mins[1] || p[1] > b->maxs[1] || p[2] < b->mins[2] ||
            p[2] > b->maxs[2]) {
            continue;
        }
        for (l = 0; l < b->np; l++) {
            if (DotProduct(p, b->p[l].n) - b->p[l].d > 0) {
                break;
            }
        }
        if (l == b->np) {
            c |= b->contents;
        }
    }
    return c;
}

/* from slidesim.c: an Olympics preset's movement cvars */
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
    const olyPhysics_t *phys = OLY_FindPhysics(name);
    const char *v;
    int i;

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
    PM_SetAutoHop(0);
    if (atof(OLY_PhysicsValue(phys, "pmove_AirControl"))) {
        ps->pm_flags |= PMF_PROMODE;
    }
    return 1;
}

static int Step(playerState_t *ps, int forward, float yaw) {
    pmove_t pm;

    memset(&pm, 0, sizeof(pm));
    pm.ps = ps;
    pm.cmd.serverTime = ps->commandTime + 8;
    pm.cmd.forwardmove = (signed char)forward;
    pm.cmd.weapon = WP_GAUNTLET;
    pm.cmd.angles[YAW] = ANGLE2SHORT(yaw) - ps->delta_angles[YAW];
    pm.tracemask = MASK_PLAYERSOLID;
    pm.trace = Trace;
    pm.pointcontents = PointContents;
    Pmove(&pm);
    return pm.waterlevel;
}

static float LineDist(const float *pt, const float *p) {
    return (p[0] - pt[0]) * cos(DEG2RAD(pt[3])) + (p[1] - pt[1]) * sin(DEG2RAD(pt[3]));
}

static float LineSide(const float *pt, const float *p) {
    return (p[1] - pt[1]) * cos(DEG2RAD(pt[3])) - (p[0] - pt[0]) * sin(DEG2RAD(pt[3]));
}

static int NearestSec(const float *o) {
    int i, best = 0;
    float bd = 1e30f;

    for (i = 0; i < numSecs; i++) {
        float dx = secs[i][1] - o[0], dy = secs[i][2] - o[1], dz = secs[i][3] - o[2];
        float d = dx * dx + dy * dy + dz * dz * 4;

        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

int main(int argc, char **argv) {
    const char *physics = argc > 2 ? argv[2] : "vq3";
    const char *pilot = argc > 3 ? argv[3] : "bot";
    float cap = argc > 4 && argv[4][0] != '-' ? atof(argv[4]) : 1100;
    int verbose = argc > 1 && !strcmp(argv[argc - 1], "-v");
    playerState_t ps;
    int t, running = 0, nextGate = 0, missed = 0, falls = 0, overRim = 0, done = 0, prevCmd;
    float startTime = 0, topSpeed = 0, maxOver = -1e9f, prev[3];

    if (argc < 2) {
        fprintf(stderr, "bobsim <world.txt> <vq3|cpm> <bot|strafe|steer|none|probe> [cap] [-v]\n");
        return 1;
    }
    Load(argv[1]);
    if (!strcmp(pilot, "strafe")) {
        cap = 100000;
    } else if (!strcmp(pilot, "steer")) {
        cap = 0;
    }
    memset(&ps, 0, sizeof(ps));
    ps.pm_type = PM_NORMAL;
    ps.gravity = 800;
    ps.speed = 320;
    ps.origin[0] = startPt[0] - 48 * cos(DEG2RAD(startPt[3]));
    ps.origin[1] = startPt[1] - 48 * sin(DEG2RAD(startPt[3]));
    ps.origin[2] = startPt[2] + 0.125f;
    ps.groundEntityNum = ENTITYNUM_WORLD;
    ps.stats[STAT_HEALTH] = 100;
    ps.weapon = WP_GAUNTLET;
    ps.commandTime = 1000;
    if (!ApplyPhysics(physics, &ps)) {
        fprintf(stderr, "unknown physics %s (vq3 or cpm)\n", physics);
        return 1;
    }
    printf("world: %d brushes, %d gates, %d path points, %d sections\n", numBrushes, numGates, numPath, numSecs);
    if (!strcmp(pilot, "probe")) {
        /* the player's box along the centre line, 40 units over the floor, section to section */
        static const vec3_t mins = {-15, -15, -24}, maxs = {15, 15, 32};
        int k, bad = 0;

        for (k = 0; k + 1 < numSecs; k++) {
            float u;

            for (u = -200; u <= 200; u += 100) {
                vec3_t a, b;
                trace_t tr;
                float *s0 = secs[k], *s1 = secs[k + 1];
                float c0 = cos(DEG2RAD(s0[5])), n0 = sin(DEG2RAD(s0[5]));
                float c1 = cos(DEG2RAD(s1[5])), n1 = sin(DEG2RAD(s1[5]));
                float l0x = -sin(DEG2RAD(s0[4])), l0y = cos(DEG2RAD(s0[4]));
                float l1x = -sin(DEG2RAD(s1[4])), l1y = cos(DEG2RAD(s1[4]));

                /* 40 units over the floor, square to it (the section's bank), as Station.world */
                VectorSet(a, s0[1] + (u * c0 - 64 * n0) * l0x, s0[2] + (u * c0 - 64 * n0) * l0y,
                          s0[3] + 64 * c0 + u * n0);
                VectorSet(b, s1[1] + (u * c1 - 64 * n1) * l1x, s1[2] + (u * c1 - 64 * n1) * l1y,
                          s1[3] + 64 * c1 + u * n1);
                Trace(&tr, a, mins, maxs, b, 0, MASK_PLAYERSOLID);
                if (tr.startsolid || tr.fraction < 1) {
                    printf("  blocked: section %d (s %.0f) u %.0f: %s fraction %.2f normal %.2f %.2f %.2f\n", k,
                           s0[0], u, tr.startsolid ? "start solid" : "hit", tr.fraction, tr.plane.normal[0],
                           tr.plane.normal[1], tr.plane.normal[2]);
                    bad++;
                }
            }
        }
        printf("probe: %d blocked\n", bad);
        return 0;
    }
    for (t = 0; t < 125 * 240 && !done; t++) {
        float *o = ps.origin, *v = ps.velocity;
        float speed = sqrt(v[0] * v[0] + v[1] * v[1]), velYaw = RAD2DEG(atan2(v[1], v[0])), yaw, aim[3];
        int forward = 127, water, k;

        if (OLY_PathAim((const float(*)[3])path, numPath, o, OLY_BobLookahead(speed), aim) < 0) {
            VectorCopy(markPt, aim);
        }
        yaw = RAD2DEG(atan2(aim[1] - o[1], aim[0] - o[0]));
        if (running && !strcmp(pilot, "none")) {
            forward = 0;
        } else if (running) {
            float dir[2], side = 0, sideVel = 0, want = yaw;

            OLY_PathBeside((const float(*)[3])path, numPath, o, v, dir, &side, &sideVel);
            yaw = OLY_BobWishYaw(velYaw, yaw, speed, side, sideVel, ps.speed, cap, &forward);
            if (getenv("BOB_STEER") && t % 12 == 0 && (ps.commandTime - startTime) / 1000.0f > atof(getenv("BOB_STEER")) &&
                (ps.commandTime - startTime) / 1000.0f < atof(getenv("BOB_STEER")) + 2) {
                printf("  steer %.2f: o %.0f %.0f vel %.0f %.0f side %.0f sideVel %.0f aim %.1f -> yaw %.1f (vel %.1f) fwd %d\n",
                       (ps.commandTime - startTime) / 1000.0f, o[0], o[1], v[0], v[1], side, sideVel, want, yaw,
                       velYaw, forward);
            }
        }
        VectorCopy(o, prev);
        prevCmd = ps.commandTime;
        {
            float e0 = 0.5f * DotProduct(v, v) + 800 * o[2], e1;
            vec3_t v0;

            VectorCopy(v, v0);
            water = Step(&ps, forward, yaw);
            e1 = 0.5f * DotProduct(v, v) + 800 * o[2];
            if (running && getenv("BOB_LOSS") && e0 - e1 > atof(getenv("BOB_LOSS"))) {
                int ks = NearestSec(o);
                printf("  loss %6.0f at s %6.0f: v %5.0f %5.0f %5.0f -> %5.0f %5.0f %5.0f  %s  u-ish\n", e0 - e1,
                       secs[ks][0], v0[0], v0[1], v0[2], v[0], v[1], v[2],
                       ps.groundEntityNum == ENTITYNUM_NONE ? "air" : "ground");
                {
                    static const vec3_t mins = {-15, -15, -24}, maxs = {15, 15, 32};
                    vec3_t end;
                    trace_t tr;

                    VectorMA(prev, 0.016f, v0, end);
                    lastHit = -1;
                    Trace(&tr, prev, mins, maxs, end, 0, MASK_PLAYERSOLID);
                    if (lastHit >= 0) {
                        const brush_t *b = &brushes[lastHit];
                        printf("    hit brush %d (%s) plane %.2f %.2f %.2f at (%.0f %.0f %.0f), bounds %.0f %.0f %.0f .. "
                               "%.0f %.0f %.0f\n", lastHit, b->contents == CONTENTS_PLAYERCLIP ? "clip" : "solid",
                               tr.plane.normal[0], tr.plane.normal[1], tr.plane.normal[2], prev[0], prev[1], prev[2],
                               b->mins[0], b->mins[1], b->mins[2], b->maxs[0], b->maxs[1], b->maxs[2]);
                        if (getenv("BOB_PLANES")) {
                            int q;

                            printf("    origin %.3f %.3f %.3f vel %.1f %.1f %.1f\n", prev[0], prev[1], prev[2], v0[0],
                                   v0[1], v0[2]);
                            for (q = 0; q < b->np; q++) {
                                const plane_t *pl = &b->p[q];
                                printf("      plane %.5f %.5f %.5f %.3f  (box corner dist %.3f)\n", pl->n[0],
                                       pl->n[1], pl->n[2], pl->d,
                                       DotProduct(prev, pl->n) - pl->d +
                                           (pl->n[0] < 0 ? -15 : 15) * pl->n[0] + (pl->n[1] < 0 ? -15 : 15) * pl->n[1] +
                                           (pl->n[2] < 0 ? -32 * pl->n[2] : 24 * -pl->n[2]));
                            }
                        }
                    }
                }
            }
        }
        speed = sqrt(v[0] * v[0] + v[1] * v[1]);
        if (!running) {
            float d0 = LineDist(startPt, prev), d1 = LineDist(startPt, o);

            if (d0 < 0 && d1 >= 0) {
                running = 1;
                startTime = prevCmd + (ps.commandTime - prevCmd) * d0 / (d0 - d1);
            }
            continue;
        }
        if (speed > topSpeed) {
            topSpeed = speed;
        }
        missed += OLY_GateStep(gates, numGates, &nextGate, prev, o);
        {
            float d0 = LineDist(markPt, prev), d1 = LineDist(markPt, o);

            if (d0 < 0 && d1 >= 0) {
                float f = d0 / (d0 - d1), pz = prev[2] + (o[2] - prev[2]) * f;
                float p[3] = {prev[0] + (o[0] - prev[0]) * f, prev[1] + (o[1] - prev[1]) * f, pz};

                if (fabs(LineSide(markPt, p)) <= width && fabs(pz - markPt[2]) <= 128) {
                    float finish = prevCmd + (ps.commandTime - prevCmd) * f;

                    missed += numGates - nextGate;
                    printf("%s %s cap %.0f: %.3f s, falls %d, missed gates %d, top speed %.0f, over the rim %d "
                           "frames (feet up to %.0f over it)\n",
                           physics, pilot, cap, (finish - startTime) / 1000.0f, falls, missed, topSpeed, overRim,
                           maxOver);
                    done = 1;
                    break;
                }
            }
        }
        k = NearestSec(o);
        {
            float u = (o[1] - secs[k][2]) * cos(DEG2RAD(secs[k][4])) - (o[0] - secs[k][1]) * sin(DEG2RAD(secs[k][4]));
            float over = o[2] - 24 - secs[k][u > 0 ? 6 : 7];

            if (secs[k][8]) {
                over = -1e9f;  /* the tube has a roof */
            }
            if (over > 0) {
                overRim++;
            }
            if (over > maxOver) {
                maxOver = over;
            }
        }
        if (water > 0) {
            int cp = nextGate - 1;

            falls++;
            if (verbose) {
                printf("  lava at s %.0f (%.0f %.0f %.0f), back to gate %d\n", secs[k][0], o[0], o[1], o[2], cp + 1);
            }
            if (cp >= 0) {  /* as the game: at the checkpoint, pushed off along it */
                VectorCopy(gates[cp].origin, o);
                o[2] += 1;
                VectorSet(v, OLY_BOB_RESTART * cos(DEG2RAD(gates[cp].yaw)), OLY_BOB_RESTART * sin(DEG2RAD(gates[cp].yaw)),
                          0);
            }
        }
        if (verbose && t % 62 == 0) {
            float *s = secs[k];
            float u = (o[1] - s[2]) * cos(DEG2RAD(s[4])) - (o[0] - s[1]) * sin(DEG2RAD(s[4]));

            printf("  %6.2f s  s %6.0f  speed %5.0f  vz %5.0f  u %5.0f  above floor %5.0f  %s\n",
                   (ps.commandTime - startTime) / 1000.0f, s[0], speed, v[2], u, o[2] - 24 - s[3],
                   ps.groundEntityNum == ENTITYNUM_NONE ? "air" : "ground");
        }
    }
    if (!done) {
        int k = NearestSec(ps.origin);

        printf("%s %s cap %.0f: DID NOT FINISH, stuck at s %.0f (%.0f %.0f %.0f), speed %.0f, falls %d\n", physics,
               pilot, cap, secs[k][0], ps.origin[0], ps.origin[1], ps.origin[2],
               sqrt(ps.velocity[0] * ps.velocity[0] + ps.velocity[1] * ps.velocity[1]), falls);
        return 2;
    }
    return 0;
}
