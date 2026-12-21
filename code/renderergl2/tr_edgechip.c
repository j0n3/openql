/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
/*
Edge chips (r_edgeChip): broken, irregular convex edges on the map's brushes,
made of real geometry when the map loads, so the silhouette changes too.

1. The faces of every solid brush of the world are rebuilt from its planes
   (windings), which gives its true edges.  An edge is kept where both of its
   faces are drawn opaque planar surfaces of the map and nothing else (another
   brush) sits on it or on either face next to it: sampled every 1.5 units, so
   an edge half buried in a wall keeps only its open stretch.
2. Each kept stretch gets two noisy depth profiles, one per face (1 to 4
   units, now and then a deeper chip), tapered to nothing at both ends.
3. The drawn planar surfaces on each face are cut back to the profile: their
   triangles are sliced into thin strips across the edge and each strip is
   clipped by its straight piece of the profile; everything else of the
   surface is left as it was.
4. The gap is closed by an irregular chamfer: the cut line on one face, one
   or two rows of points between the cut lines pushed into the brush, the cut
   line on the other face.  The vertices of the cut lines are the very ones
   the clipping made, so the chamfer is watertight with its faces.  Each half
   of the chamfer belongs to the surface of its face, whose texture, lightmap
   and vertex colour it extrapolates (projected on the face's plane).
5. The lightmap knows nothing of the chamfer's slope, so each chamfer vertex
   carries a darkening in the unused fourth component of its light direction
   (lightall: USE_EDGECHIP): turned from the light grid's light, deeper in a
   chip, darker.

The chipped copy of a surface is kept next to the original
(msurface_t.chipData); the world draws it only within r_edgeChipDistance, so
far away the 1 to 4 unit chips cost nothing and do not shimmer.  Collision,
marks and everything else that reads the map keep the original surfaces.
*/

#include "tr_local.h"

#include <SDL3/SDL.h>  // performance counter (r_edgeChipProfile)
#include <stdlib.h>  // work buffers: far more than the zone holds, all freed before the load ends
#include <ctype.h>  // isalnum (edgechip_sweep tags)

cvar_t* r_edgeChip;
cvar_t* r_edgeChipDistance;
cvar_t* r_edgeChipDepth;
cvar_t* r_edgeChipProfile;
cvar_t* r_edgeChipDebug;
cvar_t* r_edgeChipDebugPoint;
cvar_t* r_edgeChipSafety;
static cvar_t* r_edgeChipVerify;
static cvar_t* r_edgeChipCurves;
static cvar_t* r_edgeChipNetOffset;

static void R_EdgeChipSweep_f(void);
static void R_EdgeChipView_f(void);

void R_EdgeChipInit(void) {
    r_edgeChip = ri.Cvar_Get("r_edgeChip", "0", CVAR_ARCHIVE | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChip, "Broken, irregular convex edges on the map's brushes, made of real geometry when the map loads (the silhouette changes too).\n0 off, 1 on, 2 finer and more chipped. Needs vid_restart. Visual only: collision is untouched.");
    r_edgeChipDistance = ri.Cvar_Get("r_edgeChipDistance", "1024", CVAR_ARCHIVE);
    ri.Cvar_SetDescription(r_edgeChipDistance, "Surfaces farther than this (world units) draw their plain edges. 0 = chipped at any distance.");
    r_edgeChipDepth = ri.Cvar_Get("r_edgeChipDepth", "1", CVAR_ARCHIVE | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChipDepth, "Scale of the chips' depth (1: 1 to 4 units, deeper chips up to ~8), 0.25 to 3. Needs vid_restart.");
    r_edgeChipProfile = ri.Cvar_Get("r_edgeChipProfile", "0", CVAR_TEMP);
    ri.Cvar_SetDescription(r_edgeChipProfile, "Measuring aid: prints the GPU time, back end CPU time and frame interval of the next N frames (best, median, worst), then goes back to 0.");
    r_edgeChipDebug = ri.Cvar_Get("r_edgeChipDebug", "0", CVAR_TEMP | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChipDebug, "Checking aid (bits, needs vid_restart): 1 prints the load times, every stretch held back (a face covered by another brush or not drawn) and every cut left whole, and writes edgechip/<map>_leaks<pass>.txt, 4 checks the seal without dropping a stretch, 8 leaves the stretches near r_edgeChipDebugPoint plain, 16 audits every chip, net and hull triangle (texture stretched, outside every brush, in a brush that cannot hide it: sky, see-through) and prints the counts, 32 builds the safety nets and inner hulls as before FX-58 (to check the audit finds them), 2 writes edgechip/<map>_cams.txt, camera views of the chipped edges, and keeps what edgechip_sweep needs.");
    r_edgeChipVerify = ri.Cvar_Get("r_edgeChipVerify", "0", CVAR_ARCHIVE | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChipVerify, "r_edgeChip: at load, prove every chip sealed (no open edge the plain map did not have) and leave plain the stretches that are not; slower to load. 0 off (the inner hulls and safety nets stand behind the chips), 1 on. Needs vid_restart.");
    r_edgeChipSafety = ri.Cvar_Get("r_edgeChipSafety", "1", CVAR_ARCHIVE | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChipSafety, "r_edgeChip: safety nets under the chips (a sunk copy of each chipped face, a V under each stretch, an inner hull in every solid brush near a chip), never seen while the chipped geometry is whole. 0 off, 1 on. Needs vid_restart.");
    r_edgeChipDebugPoint = ri.Cvar_Get("r_edgeChipDebugPoint", "", CVAR_TEMP);
    ri.Cvar_SetDescription(r_edgeChipDebugPoint, "Checking aid: \"x y z radius\": at load, writes edgechip/<map>_near.obj, the plain and the chipped triangles of the surfaces there, and prints the stretches and brushes there.");
    r_edgeChipNetOffset = ri.Cvar_Get("r_edgeChipNetOffset", "1 8", CVAR_TEMP);
    ri.Cvar_SetDescription(r_edgeChipNetOffset, "Checking aid: \"factor units\", the polygon offset the safety nets are drawn with, so they stay behind their faces in the depth buffer at any distance (units: steps of the depth buffer). \"0 0\" draws them as before FX-69, to see them fight.");
    r_edgeChipCurves = ri.Cvar_Get("r_edgeChipCurves", "1", CVAR_ARCHIVE | CVAR_LATCH);
    ri.Cvar_SetDescription(r_edgeChipCurves, "r_edgeChip: also chips the sharp edge between two curves (the rim of a rounded corner or of a round pillar's top), which no brush owns. 0 off, 1 on. Needs vid_restart.");
    ri.Cmd_AddCommand("edgechip_sweep", R_EdgeChipSweep_f);
    ri.Cmd_AddCommand("edgechip_view", R_EdgeChipView_f);
}

/*
=============================================================================
r_edgeChipProfile: whole frame timings, to compare r_edgeChipDistance 0
(everything chipped) with a tiny one (nothing) on the same frozen view
=============================================================================
*/

#define ECP_QUERIES 4
#define ECP_SAMPLES 512

static struct {
    GLuint queries[ECP_QUERIES];
    qboolean pending[ECP_QUERIES];
    int index;
    qboolean active;
    float gpu[ECP_SAMPLES], cpu[ECP_SAMPLES], frame[ECP_SAMPLES];
    int numGpu, numCpu, numFrame;
    Uint64 start, lastStart;
} ecp;

static int ECP_Cmp(const void* a, const void* b) {
    float fa = *(const float*)a, fb = *(const float*)b;
    return (fa > fb) - (fa < fb);
}

static void ECP_Report(const char* what, float* v, int n) {
    double sum = 0.0;
    int i;

    qsort(v, n, sizeof(v[0]), ECP_Cmp);
    for (i = 0; i < n; i++)
        sum += v[i];
    ri.Printf(PRINT_ALL, "edgechip profile %s: %.3f ms best, %.3f median, %.3f worst, %.3f average, %.3f p99 over %d frames\n", what, v[0], v[n / 2], v[n - 1],
              sum / n, v[MIN(n - 1, (int)(0.99f * n))], n);
}

void RB_EdgeChipProfileBegin(void) {
    int i, want = r_edgeChipProfile->integer;
    Uint64 now = SDL_GetPerformanceCounter();

    ecp.active = qfalse;
    if (want <= 0) {
        ecp.numGpu = ecp.numCpu = ecp.numFrame = 0;
        ecp.lastStart = 0;
        return;
    }
    want = MIN(want, ECP_SAMPLES);

    if (!ecp.queries[0])
        qglGenQueries(ECP_QUERIES, ecp.queries);
    for (i = 0; i < ECP_QUERIES; i++) {
        GLint available = 0;
        GLuint elapsed;

        if (!ecp.pending[i])
            continue;
        qglGetQueryObjectiv(ecp.queries[i], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available)
            continue;
        qglGetQueryObjectuiv(ecp.queries[i], GL_QUERY_RESULT, &elapsed);
        ecp.pending[i] = qfalse;
        if (ecp.numGpu < ECP_SAMPLES)
            ecp.gpu[ecp.numGpu++] = elapsed / 1.0e6f;
    }

    if (ecp.lastStart && ecp.numFrame < ECP_SAMPLES)
        ecp.frame[ecp.numFrame++] = (float)((double)(now - ecp.lastStart) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    ecp.lastStart = now;

    if (ecp.numGpu >= want && ecp.numCpu >= want && ecp.numFrame >= want) {
        ECP_Report("gpu", ecp.gpu, ecp.numGpu);
        ECP_Report("back end cpu", ecp.cpu, ecp.numCpu);
        ECP_Report("frame interval", ecp.frame, ecp.numFrame);
        ecp.numGpu = ecp.numCpu = ecp.numFrame = 0;
        ecp.lastStart = 0;
        ri.Cvar_Set("r_edgeChipProfile", "0");
        return;
    }

    ecp.start = now;
    if (ecp.pending[ecp.index])
        return;
    qglBeginQuery(GL_TIME_ELAPSED, ecp.queries[ecp.index]);
    ecp.active = qtrue;
}

void RB_EdgeChipProfileEnd(void) {
    if (r_edgeChipProfile->integer <= 0 || !ecp.start)
        return;
    if (ecp.numCpu < ECP_SAMPLES)
        ecp.cpu[ecp.numCpu++] = (float)((double)(SDL_GetPerformanceCounter() - ecp.start) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    ecp.start = 0;
    if (!ecp.active)
        return;
    qglEndQuery(GL_TIME_ELAPSED);
    ecp.pending[ecp.index] = qtrue;
    ecp.index = (ecp.index + 1) % ECP_QUERIES;
    ecp.active = qfalse;
}

static int ecs_framePhase = -1;  // see-through sweep: 0, 2 plain, 1 chipped, -1 no sweep this frame
static qboolean ecs_natural;     // chipped as r_edgeChipDistance says, not everything

qboolean R_EdgeChipNear(const msurface_t* surf) {
    const float* o = tr.viewParms.or.origin;
    float d, dist2 = 0.0f, max;
    int i;

    if (ecs_framePhase == 0 || ecs_framePhase == 2 || (ecs_framePhase == 1 && !ecs_natural))
        return ecs_framePhase == 1;

    max = r_edgeChipDistance->value;
    if (max <= 0.0f)
        return qtrue;

    for (i = 0; i < 3; i++) {
        if (o[i] < surf->cullinfo.bounds[0][i])
            d = surf->cullinfo.bounds[0][i] - o[i];
        else if (o[i] > surf->cullinfo.bounds[1][i])
            d = o[i] - surf->cullinfo.bounds[1][i];
        else
            continue;
        dist2 += d * d;
    }

    return dist2 < max * max;
}

/*
=============================================================================
small growable arrays (libc memory, freed at the end of the load)
=============================================================================
*/

#define EC_GROW(ptr, num, max, need)                                       \
    do {                                                                   \
        if ((num) + (need) > (max)) {                                      \
            int newMax_ = (max) ? (max) * 2 : 256;                         \
            void* newPtr_;                                                 \
            while (newMax_ < (num) + (need))                               \
                newMax_ *= 2;                                              \
            newPtr_ = malloc(newMax_ * sizeof(*(ptr)));                 \
            if (ptr) {                                                     \
                Com_Memcpy(newPtr_, (ptr), (num) * sizeof(*(ptr)));        \
                free(ptr);                                              \
            }                                                              \
            (ptr) = newPtr_;                                               \
            (max) = newMax_;                                               \
        }                                                                  \
    } while (0)

#define EC_FREE(ptr)        \
    do {                    \
        if (ptr)            \
            free(ptr);   \
        (ptr) = NULL;       \
    } while (0)

/*
=============================================================================
noise
=============================================================================
*/

static unsigned EC_Hash(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static float EC_Rand(unsigned seed, int i) {
    return (float)(EC_Hash(seed ^ EC_Hash((unsigned)i * 0x9e3779b9U + 0x632be5abU)) & 0xffffff) / 16777216.0f;
}

static float EC_Noise(unsigned seed, float x) {
    int i = (int)floor(x);
    float f = x - (float)i;

    f = f * f * (3.0f - 2.0f * f);
    return EC_Rand(seed, i) + (EC_Rand(seed, i + 1) - EC_Rand(seed, i)) * f;
}

static float EC_Smooth(float x) {
    x = Com_Clamp(0.0f, 1.0f, x);
    return x * x * (3.0f - 2.0f * x);
}

/*
=============================================================================
brush windings (double precision: the base winding spans the whole world)
=============================================================================
*/

#define EC_MAX_WPTS 64

typedef struct {
    int n;
    double p[EC_MAX_WPTS][3];
} ecWinding_t;

static void EC_BaseWinding(const vec3_t normal, float dist, ecWinding_t* w) {
    double up[3], right[3], org[3], nrm[3], d, len;
    int i, axis = 0;
    double max = -1.0;

    for (i = 0; i < 3; i++) {
        nrm[i] = normal[i];
        if (fabs(nrm[i]) > max) {
            max = fabs(nrm[i]);
            axis = i;
        }
    }

    up[0] = up[1] = up[2] = 0.0;
    if (axis == 2)
        up[0] = 1.0;
    else
        up[2] = 1.0;

    d = up[0] * nrm[0] + up[1] * nrm[1] + up[2] * nrm[2];
    for (i = 0; i < 3; i++)
        up[i] -= d * nrm[i];
    len = sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    for (i = 0; i < 3; i++) {
        up[i] *= 131072.0 / len;
        org[i] = nrm[i] * dist;
    }

    right[0] = up[1] * nrm[2] - up[2] * nrm[1];
    right[1] = up[2] * nrm[0] - up[0] * nrm[2];
    right[2] = up[0] * nrm[1] - up[1] * nrm[0];

    w->n = 4;
    for (i = 0; i < 3; i++) {
        w->p[0][i] = org[i] - right[i] + up[i];
        w->p[1][i] = org[i] + right[i] + up[i];
        w->p[2][i] = org[i] + right[i] - up[i];
        w->p[3][i] = org[i] - right[i] - up[i];
    }
}

// keeps the part behind the plane
static void EC_ClipWinding(ecWinding_t* w, const vec3_t normal, float dist) {
    ecWinding_t out;
    double dists[EC_MAX_WPTS + 1];
    int sides[EC_MAX_WPTS + 1];
    int i, j, front = 0;
    const double eps = 0.01;

    for (i = 0; i < w->n; i++) {
        dists[i] = w->p[i][0] * normal[0] + w->p[i][1] * normal[1] + w->p[i][2] * normal[2] - dist;
        if (dists[i] > eps) {
            sides[i] = 1;
            front++;
        } else if (dists[i] < -eps) {
            sides[i] = -1;
        } else {
            sides[i] = 0;
        }
    }
    if (!front)
        return;

    dists[i] = dists[0];
    sides[i] = sides[0];

    out.n = 0;
    for (i = 0; i < w->n && out.n < EC_MAX_WPTS - 1; i++) {
        const double* p1 = w->p[i];
        const double* p2 = w->p[(i + 1) % w->n];

        if (sides[i] <= 0) {
            for (j = 0; j < 3; j++)
                out.p[out.n][j] = p1[j];
            out.n++;
        }
        if (sides[i] == 0 || sides[i + 1] == 0 || sides[i] == sides[i + 1])
            continue;

        {
            double t = dists[i] / (dists[i] - dists[i + 1]);
            for (j = 0; j < 3; j++)
                out.p[out.n][j] = p1[j] + t * (p2[j] - p1[j]);
            out.n++;
        }
    }

    *w = out;
}

/*
=============================================================================
map data
=============================================================================
*/

typedef struct {
    int brush;
    int planeNum;
    vec3_t normal;
    float dist;
    int firstPt, numPts;  // winding (ec.pts), numPts 0: no face
    vec3_t mins, maxs;
    int firstCand, numCand;  // coplanar drawn surfaces (ec.cands)
} ecSide_t;

typedef struct {
    float dist;
    int surf;
} ecFaceRef_t;

// one open stretch of one convex edge
typedef struct {
    int side[2];
    vec3_t org, dir, bis;
    vec3_t n[2], t[2];  // face normals, in plane directions away from the edge
    float ua, ub;
    int firstSample, numSamples;  // ec.su, ec.sd[2], ec.sr
    float vmax[2];
    unsigned seed;
    float uw0, uwSign;  // along the edge's line, the same for every stretch on it: uw0 + uwSign * u
    int flipS;          // its faces the other way round than the line's order
    int join[2];        // at ua, ub: the stretch goes on in a neighbour (no taper there)
    int dropped;    // its chip could not be shown sealed: left plain
    int stripKind;  // EC_STRIP_* of its last build
    int stripSurf;  // the surface holding its chamfer's first piece (and its V), -1 none
} ecEdge_t;

// a piece of the cut line a clipped polygon left on a face
typedef struct {
    int edge, side, surf;
    float ua, ub;
    vec3_t pa, pb;
} ecSeg_t;

typedef struct {
    vec3_t xyz;
    vec2_t st, lm;
    vec4_t color;
} ecVert_t;

#define EC_MAX_PPTS 40

typedef struct {
    int n;
    ecVert_t v[EC_MAX_PPTS];
} ecPoly_t;

typedef struct {
    ecVert_t* v;
    int numV, maxV;
    int* first;
    int* count;
    int numP, maxP;
} ecPolys_t;

// output of one surface
typedef struct {
    srfVert_t* verts;
    float* shade;
    int numVerts, maxVerts;
    int* indexes;
    int numIndexes, maxIndexes;
    int numFaceIndexes;  // the cut faces; the chamfers follow
    int* safe[2];        // safety nets (sunk face, V): outside the sealing proof
    int numSafe[2], maxSafe[2];
    int* lid;  // face pieces a rim lid cut after the chamfers were built: face, drawn with the faces
    int numLid, maxLid;
    int hullFrom;  // safe[1] from here on: inner hulls (before: the Vs)
    int* hash;
    int hashSize;
    int* next;
    int maxNext;
} ecBuild_t;

typedef struct {
    world_t* w;
    int level;
    float depthScale;

    const dbrush_t* brushes;
    int numBrushes;
    const dbrushside_t* sides;
    const dnode_t* nodes;
    int numNodes;
    const dleaf_t* leafs;
    int numLeafs;
    const int* leafBrushes;
    int numLeafBrushes;
    int numBrushSides;
    byte* brushSolid;

    ecSide_t* bsides;  // one per brush side of the world model
    int numBSides;
    int* brushFirstSide;

    vec3_t* pts;
    int numPts, maxPts;

    ecFaceRef_t* faces;
    int numFaces;
    byte* surfOk;

    int* cands;
    int numCands, maxCands;

    ecEdge_t* edges;
    int numEdges, maxEdges;

    float* su;
    float* sd[2];
    float* sr;
    float* sr2;
    int numSamples, maxSamples;

    ecSeg_t* segs;
    int numSegs, maxSegs;

    // per surface list of (edge, side) bands
    int* surfFirstBand;
    int* surfNumBands;
    int* bandEdge;
    int numBands;

    ecBuild_t* builds;  // per surface, only for chipped ones
    int numEdgesFound, numEdgesExposed, numEdgesOverlap;
    int numSamplesClamped, numCutFailed, numTJunctionPolys;
    int numPasses, numDropped, numLeaksLeft, numLeaksUnplaced, numConformed;
    int numHulls, numHullTris, numHullDropped, numHullUnsafe;
    int* pairs;  // (surface, partner) of surfaces sharing a chipped edge
    int numPairs, maxPairs;
} ecState_t;

static ecState_t ec;

/*
=============================================================================
Lump validation: the map file comes from servers, treat it as untrusted
=============================================================================
*/

#define EC_MAX_BRUSH_SIDES 1024
#define EC_MAX_TOTAL_SIDES (4 * 1024 * 1024)

// Lump within the file and a whole number of elements; its element count in *count.
static qboolean EC_Lump(const dheader_t* header, int fileLen, int lump, size_t size, int* count) {
    const lump_t* l = &header->lumps[lump];

    *count = 0;
    if (l->fileofs < 0 || l->filelen < 0 || (long long)l->fileofs + l->filelen > fileLen)
        return qfalse;
    if (l->filelen % size)
        return qfalse;
    *count = l->filelen / size;
    return qtrue;
}

// Every node's plane and children in range; otherwise point queries are disabled.
static qboolean EC_ValidNodes(void) {
    int n, c;

    for (n = 0; n < ec.numNodes; n++) {
        const dnode_t* node = &ec.nodes[n];
        if (node->planeNum < 0 || node->planeNum >= ec.w->numplanes)
            return qfalse;
        for (c = 0; c < 2; c++) {
            int child = node->children[c];
            if (child >= 0 ? child >= ec.numNodes : (-1 - child) >= ec.numLeafs)
                return qfalse;
        }
    }
    return qtrue;
}

// A brush whose sides are all inside the brushsides lump and whose planes all exist.
static qboolean EC_ValidBrush(const dbrush_t* brush) {
    int i;

    if (brush->numSides < 1 || brush->numSides > EC_MAX_BRUSH_SIDES)
        return qfalse;
    if (brush->firstSide < 0 || (long long)brush->firstSide + brush->numSides > ec.numBrushSides)
        return qfalse;
    for (i = 0; i < brush->numSides; i++) {
        int pn = ec.sides[brush->firstSide + i].planeNum;
        if (pn < 0 || pn >= ec.w->numplanes)
            return qfalse;
    }
    return qtrue;
}

/*
=============================================================================
point queries
=============================================================================
*/

static qboolean EC_PointInSolid(const vec3_t p) {
    int num = 0, i, j, steps;

    if (!ec.numNodes)
        return qfalse;

    // nodes were validated in EC_ValidNodes; the step cap only guards against cycles
    for (steps = 0; num >= 0; steps++) {
        const dnode_t* node;
        if (steps > ec.numNodes)
            return qfalse;
        node = &ec.nodes[num];
        const cplane_t* plane = &ec.w->planes[node->planeNum];
        float d = DotProduct(p, plane->normal) - plane->dist;

        num = (d >= 0.0f) ? node->children[0] : node->children[1];
    }

    num = -1 - num;
    if (num < 0 || num >= ec.numLeafs)
        return qfalse;
    if (ec.leafs[num].firstLeafBrush < 0 || ec.leafs[num].numLeafBrushes < 0 ||
        (long long)ec.leafs[num].firstLeafBrush + ec.leafs[num].numLeafBrushes > ec.numLeafBrushes)
        return qfalse;

    for (i = 0; i < ec.leafs[num].numLeafBrushes; i++) {
        int lb = ec.leafs[num].firstLeafBrush + i;
        int b;
        const dbrush_t* brush;

        if (lb < 0 || lb >= ec.numLeafBrushes)
            continue;
        b = ec.leafBrushes[lb];
        if (b < 0 || b >= ec.numBrushes || !ec.brushSolid[b])
            continue;

        brush = &ec.brushes[b];
        for (j = 0; j < brush->numSides; j++) {
            const cplane_t* plane = &ec.w->planes[ec.sides[brush->firstSide + j].planeNum];
            if (DotProduct(p, plane->normal) - plane->dist > -0.05f)
                break;
        }
        if (j == brush->numSides)
            return qtrue;
    }

    return qfalse;
}

// a point in the map's open space: a leaf of a cluster (not the void outside) and in no solid brush
static qboolean EC_PointOpen(const vec3_t p) {
    int num = 0, steps;

    if (!ec.numNodes)
        return qfalse;
    for (steps = 0; num >= 0; steps++) {
        const cplane_t* plane;
        if (steps > ec.numNodes)
            return qfalse;
        plane = &ec.w->planes[ec.nodes[num].planeNum];
        num = (DotProduct(p, plane->normal) - plane->dist >= 0.0f) ? ec.nodes[num].children[0] : ec.nodes[num].children[1];
    }
    num = -1 - num;
    if (num < 0 || num >= ec.numLeafs || ec.leafs[num].cluster < 0)
        return qfalse;
    return !EC_PointInSolid(p);
}

static void EC_PlaneAxes(const vec3_t normal, int* a0, int* a1) {
    int axis = 0;

    if (fabs(normal[1]) > fabs(normal[axis]))
        axis = 1;
    if (fabs(normal[2]) > fabs(normal[axis]))
        axis = 2;
    *a0 = (axis + 1) % 3;
    *a1 = (axis + 2) % 3;
}

// barycentric coordinates of p in a triangle, in the plane's two major axes
static qboolean EC_Bary(const float* a, const float* b, const float* c, const float* p, int a0, int a1, float bary[3]) {
    float d = (b[a0] - a[a0]) * (c[a1] - a[a1]) - (c[a0] - a[a0]) * (b[a1] - a[a1]);

    if (fabs(d) < 1e-8f)
        return qfalse;

    bary[1] = ((p[a0] - a[a0]) * (c[a1] - a[a1]) - (c[a0] - a[a0]) * (p[a1] - a[a1])) / d;
    bary[2] = ((b[a0] - a[a0]) * (p[a1] - a[a1]) - (p[a0] - a[a0]) * (b[a1] - a[a1])) / d;
    bary[0] = 1.0f - bary[1] - bary[2];
    return qtrue;
}

// is a point of the side's plane on a drawn triangle (the last one found is tried first)
static const ecSide_t* ec_coveredSide;
static int ec_coveredCand, ec_coveredTri;

static qboolean EC_Covered(const ecSide_t* side, const vec3_t p) {
    int c, i, a0, a1;

    EC_PlaneAxes(side->normal, &a0, &a1);

    if (ec_coveredSide == side) {
        srfBspSurface_t* cv = (srfBspSurface_t*)ec.w->surfaces[ec.cands[side->firstCand + ec_coveredCand]].data;
        float bary[3];

        i = ec_coveredTri;
        if (EC_Bary(cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz, p, a0, a1, bary) &&
            bary[0] >= -0.001f && bary[1] >= -0.001f && bary[2] >= -0.001f)
            return qtrue;
    }

    for (c = 0; c < side->numCand; c++) {
        msurface_t* surf = &ec.w->surfaces[ec.cands[side->firstCand + c]];
        srfBspSurface_t* cv = (srfBspSurface_t*)surf->data;

        if (p[0] < surf->cullinfo.bounds[0][0] - 0.1f || p[0] > surf->cullinfo.bounds[1][0] + 0.1f ||
            p[1] < surf->cullinfo.bounds[0][1] - 0.1f || p[1] > surf->cullinfo.bounds[1][1] + 0.1f ||
            p[2] < surf->cullinfo.bounds[0][2] - 0.1f || p[2] > surf->cullinfo.bounds[1][2] + 0.1f)
            continue;

        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            float bary[3];
            if (!EC_Bary(cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz, p, a0, a1, bary))
                continue;
            if (bary[0] >= -0.001f && bary[1] >= -0.001f && bary[2] >= -0.001f) {
                ec_coveredSide = side;
                ec_coveredCand = c;
                ec_coveredTri = i;
                return qtrue;
            }
        }
    }

    return qfalse;
}

/*
=============================================================================
eligible surfaces
=============================================================================
*/

static qboolean EC_SurfaceOk(const msurface_t* surf) {
    const shader_t* sh = surf->shader;
    const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
    int s;

    if (!cv || cv->surfaceType != SF_FACE || cv->numIndexes < 3)
        return qfalse;
    if (!sh || sh->defaultShader || sh->isSky || sh->isPortal || sh->polygonOffset || sh->sort != SS_OPAQUE)
        return qfalse;
    if (sh->cullType == CT_TWO_SIDED || ShaderRequiresCPUDeforms(sh) || sh->numDeforms)
        return qfalse;
    if (sh->surfaceFlags & (SURF_NODRAW | SURF_SKY))
        return qfalse;
    if (!sh->stages[0])
        return qfalse;
    for (s = 0; s < MAX_SHADER_STAGES && sh->stages[s]; s++) {
        if (sh->stages[s]->stateBits & GLS_ATEST_BITS)
            return qfalse;
    }
    return qtrue;
}

/*
What the sides of a brush look like, from their shaders (a side the map
compiler took out still counts: its shader says what the brush is made of).
A sky side is drawn at infinity: nothing at its plane hides what is inside
the brush, so geometry there would cover the sky.
*/
#define EC_LOOK_SHOWS 1  // an opaque drawn side
#define EC_LOOK_CLEAR 2  // a side that can be seen through: blended, alpha tested, portal, translucent
#define EC_LOOK_SKY 4    // a sky side

static int EC_BrushLook(int b) {
    const dbrush_t* brush = &ec.brushes[b];
    int i, look = 0;

    for (i = 0; i < brush->numSides; i++) {
        int sh = ec.sides[brush->firstSide + i].shaderNum, st;
        const dshader_t* ds;
        const shader_t* rs;
        qboolean see;

        if (sh < 0 || sh >= ec.w->numShaders)
            continue;
        ds = &ec.w->shaders[sh];
        // the compiler's name for a side it gave no shader (a clip brush's bevel): says nothing of the brush
        if (!Q_stricmp(ds->shader, "noshader"))
            continue;
        rs = (ds->surfaceFlags & SURF_NODRAW) ? NULL : R_FindShaderByName(ds->shader);
        if ((ds->surfaceFlags & SURF_SKY) || (rs && rs->isSky)) {
            look |= EC_LOOK_SKY;
            continue;
        }
        if (ds->surfaceFlags & SURF_NODRAW)
            continue;
        // a shader no drawn surface registered (every face of it taken out): only its flags tell
        if (rs == tr.defaultShader)
            rs = NULL;
        see = (ds->contentFlags & CONTENTS_TRANSLUCENT) || (rs && (rs->isPortal || rs->sort != SS_OPAQUE));
        for (st = 0; rs && st < MAX_SHADER_STAGES && rs->stages[st] && !see; st++) {
            if (rs->stages[st]->stateBits & GLS_ATEST_BITS)
                see = qtrue;
        }
        look |= see ? EC_LOOK_CLEAR : EC_LOOK_SHOWS;
    }
    return look;
}

static int EC_FaceRefCmp(const void* a, const void* b) {
    float d = ((const ecFaceRef_t*)a)->dist - ((const ecFaceRef_t*)b)->dist;
    return (d < 0.0f) ? -1 : (d > 0.0f) ? 1 : 0;
}

/*
=============================================================================
step 1: windings, candidate surfaces
=============================================================================
*/

static void EC_BuildSides(void) {
    int b, i, j, k;

    ec.bsides = calloc(ec.numBSides + 1, sizeof(*ec.bsides));
    if (!ec.bsides) {
        // out of memory: chip nothing
        ec.numBSides = 0;
        for (b = 0; b < ec.numBrushes; b++) {
            ec.brushFirstSide[b] = -1;
            ec.brushSolid[b] = 0;
        }
        return;
    }

    for (b = 0; b < ec.numBrushes; b++) {
        const dbrush_t* brush = &ec.brushes[b];
        int first = ec.brushFirstSide[b];

        if (first < 0)
            continue;

        for (i = 0; i < brush->numSides; i++) {
            ecSide_t* side = &ec.bsides[first + i];
            const cplane_t* plane;
            ecWinding_t wd;

            side->brush = b;
            side->planeNum = ec.sides[brush->firstSide + i].planeNum;
            plane = &ec.w->planes[side->planeNum];
            VectorCopy(plane->normal, side->normal);
            side->dist = plane->dist;

            if (!ec.brushSolid[b])
                continue;

            EC_BaseWinding(side->normal, side->dist, &wd);
            for (j = 0; j < brush->numSides && wd.n >= 3; j++) {
                const cplane_t* p2;
                if (j == i)
                    continue;
                p2 = &ec.w->planes[ec.sides[brush->firstSide + j].planeNum];
                if (ec.sides[brush->firstSide + j].planeNum == side->planeNum)
                    continue;
                EC_ClipWinding(&wd, p2->normal, p2->dist);
            }
            if (wd.n < 3)
                continue;

            // area
            {
                double area = 0.0;
                for (k = 2; k < wd.n; k++) {
                    double e1[3], e2[3], c[3];
                    int m;
                    for (m = 0; m < 3; m++) {
                        e1[m] = wd.p[k - 1][m] - wd.p[0][m];
                        e2[m] = wd.p[k][m] - wd.p[0][m];
                    }
                    c[0] = e1[1] * e2[2] - e1[2] * e2[1];
                    c[1] = e1[2] * e2[0] - e1[0] * e2[2];
                    c[2] = e1[0] * e2[1] - e1[1] * e2[0];
                    area += 0.5 * sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
                }
                if (area < 1.0)
                    continue;
            }

            EC_GROW(ec.pts, ec.numPts, ec.maxPts, wd.n);
            side->firstPt = ec.numPts;
            side->numPts = wd.n;
            ClearBounds(side->mins, side->maxs);
            for (k = 0; k < wd.n; k++) {
                VectorSet(ec.pts[ec.numPts], wd.p[k][0], wd.p[k][1], wd.p[k][2]);
                AddPointToBounds(ec.pts[ec.numPts], side->mins, side->maxs);
                ec.numPts++;
            }
        }
    }
}

static void EC_FindCandidates(void) {
    int i, s;

    // planar drawn surfaces sorted by their plane's distance
    ec.surfOk = malloc(ec.w->numsurfaces);
    ec.faces = malloc(sizeof(*ec.faces) * (ec.w->numsurfaces + 1));
    ec.numFaces = 0;
    for (i = 0; i < ec.w->numWorldSurfaces; i++) {
        msurface_t* surf = &ec.w->surfaces[i];

        ec.surfOk[i] = EC_SurfaceOk(surf);
        if (!ec.surfOk[i])
            continue;
        ec.faces[ec.numFaces].dist = ((srfBspSurface_t*)surf->data)->cullPlane.dist;
        ec.faces[ec.numFaces].surf = i;
        ec.numFaces++;
    }
    for (; i < ec.w->numsurfaces; i++)
        ec.surfOk[i] = 0;

    qsort(ec.faces, ec.numFaces, sizeof(*ec.faces), EC_FaceRefCmp);

    for (s = 0; s < ec.numBSides; s++) {
        ecSide_t* side = &ec.bsides[s];
        int lo = 0, hi = ec.numFaces;

        if (!side->numPts)
            continue;

        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (ec.faces[mid].dist < side->dist - 0.1f)
                lo = mid + 1;
            else
                hi = mid;
        }

        side->firstCand = ec.numCands;
        for (i = lo; i < ec.numFaces && ec.faces[i].dist <= side->dist + 0.1f; i++) {
            msurface_t* surf = &ec.w->surfaces[ec.faces[i].surf];
            srfBspSurface_t* cv = (srfBspSurface_t*)surf->data;

            if (DotProduct(cv->cullPlane.normal, side->normal) < 0.999f)
                continue;
            if (surf->cullinfo.bounds[0][0] > side->maxs[0] + 1.0f || surf->cullinfo.bounds[1][0] < side->mins[0] - 1.0f ||
                surf->cullinfo.bounds[0][1] > side->maxs[1] + 1.0f || surf->cullinfo.bounds[1][1] < side->mins[1] - 1.0f ||
                surf->cullinfo.bounds[0][2] > side->maxs[2] + 1.0f || surf->cullinfo.bounds[1][2] < side->mins[2] - 1.0f)
                continue;

            EC_GROW(ec.cands, ec.numCands, ec.maxCands, 1);
            ec.cands[ec.numCands++] = ec.faces[i].surf;
        }
        side->numCand = ec.numCands - side->firstCand;
    }
}

/*
=============================================================================
step 2: open convex edges and their depth profiles
=============================================================================
*/

#define EC_SAMPLE_STEP 1.5f
#define EC_MIN_RUN 6.0f
#define EC_TAPER 4.0f
#define EC_MAX_EDGES 65536

static float EC_SideWidth(const ecSide_t* side, const vec3_t org, const vec3_t t) {
    float width = 0.0f;
    int i;

    for (i = 0; i < side->numPts; i++) {
        vec3_t d;
        VectorSubtract(ec.pts[side->firstPt + i], org, d);
        width = MAX(width, DotProduct(d, t));
    }
    return width;
}

/*
How far a face can be cut back from its edge at u: the face must go on being a
drawn surface with open space in front of it (no other brush sitting on it)
all the way, or the cut would open the inside of that other brush, whose
faces against this one were never drawn.
*/
#define EC_FREE_STEP 0.5f

/*
How far a face is free, from the edge in along the face: up to where the
face stops being drawn, or where a solid brush sits on it.  Exact along each
ray, against the triangles and brushes gathered around the stretch once.
*/
static int EC_IntervalCmp(const void* a, const void* b) {
    float d = ((const float*)a)[0] - ((const float*)b)[0];
    return (d < 0.0f) ? -1 : (d > 0.0f) ? 1 : 0;
}

#define EC_BGRID_CELL 64.0f
#define EC_BGRID_HASH (1 << 14)        // buckets at least: as many as entries (a power of two), up to EC_BGRID_MAXHASH
#define EC_BGRID_MAXHASH (1 << 23)
#define EC_BGRID_MAXCELLS 4096         // a brush over more cells goes to the list tested every time
#define EC_BGRID_MAXENTRIES (8 << 20)  // all brushes together; past it, brushes go to that list too
#define EC_GRID_MAXQUERY 65536         // a query box over more cells looks at every brush

static struct {
    int* head;  // hashMask + 1 buckets
    unsigned hashMask;
    int *next, *brush;
    int num, max, maxBrush;
    vec3_t* mins;
    vec3_t* maxs;
    int* stamp;
    int curStamp;
    int* big;  // brushes not in the grid (huge, or no box): tested every time
    int numBig;
} ecb;

static struct {
    const float** tri;  // 3 corners each
    int numTris, maxTris;
    int* brush;
    int numBrushes, maxBrushes;
    float (*iv)[2];
    int maxIv;
    qboolean failed;  // what stands around is not known (out of memory): nothing is free
} ecf;

// the bucket of a cell is this & ecb.hashMask
static unsigned EC_BGridHash(int x, int y, int z) {
    return EC_Hash((unsigned)x * 73856093U ^ (unsigned)y * 19349663U ^ (unsigned)z * 83492791U);
}

// the grid cells of a box, clamped to the world; returns how many (0 when the box is empty or not a number)
static double EC_BGridCells(const vec3_t mins, const vec3_t maxs, int lo[3], int hi[3]) {
    double n = 1.0;
    int i;

    for (i = 0; i < 3; i++) {
        float a = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, mins[i]);
        float b = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, maxs[i]);
        if (!(a <= b))
            return 0.0;
        lo[i] = (int)floor(a / EC_BGRID_CELL);
        hi[i] = (int)floor(b / EC_BGRID_CELL);
        n *= (double)(hi[i] - lo[i] + 1);
    }
    return n;
}

// a coarse grid of the solid brushes by their bounds (the axial planes every compiled brush has)
static void EC_BuildBrushGrid(void) {
    int b, i, x, y, z;
    unsigned hashSize;

    EC_FREE(ecb.head);
    ecb.mins = malloc((ec.numBrushes + 1) * sizeof(vec3_t));
    ecb.maxs = malloc((ec.numBrushes + 1) * sizeof(vec3_t));
    ecb.stamp = calloc(ec.numBrushes + 1, sizeof(int));
    ecb.big = malloc((ec.numBrushes + 1) * sizeof(int));
    ecb.num = ecb.numBig = 0;
    if (!ecb.mins || !ecb.maxs || !ecb.stamp || !ecb.big) {
        EC_FREE(ecb.stamp);  // nothing gathered: see EC_GatherFree
        return;
    }
    for (b = 0; b < ec.numBrushes; b++) {
        const dbrush_t* brush = &ec.brushes[b];
        int lo[3], hi[3], found = 0;

        if (!ec.brushSolid[b])
            continue;
        VectorSet(ecb.mins[b], -MAX_WORLD_COORD, -MAX_WORLD_COORD, -MAX_WORLD_COORD);
        VectorSet(ecb.maxs[b], MAX_WORLD_COORD, MAX_WORLD_COORD, MAX_WORLD_COORD);
        for (i = 0; i < brush->numSides; i++) {
            const cplane_t* pl = &ec.w->planes[ec.sides[brush->firstSide + i].planeNum];
            int a;
            for (a = 0; a < 3; a++) {
                if (pl->normal[a] == 1.0f) {
                    ecb.maxs[b][a] = MIN(ecb.maxs[b][a], pl->dist);
                    found |= 1 << a;
                } else if (pl->normal[a] == -1.0f) {
                    ecb.mins[b][a] = MAX(ecb.mins[b][a], -pl->dist);
                    found |= 8 << a;
                }
            }
        }
        if (found != 63) {
            // (never seen) no box: tested every time, as big as the world
            VectorSet(ecb.mins[b], -MAX_WORLD_COORD, -MAX_WORLD_COORD, -MAX_WORLD_COORD);
            VectorSet(ecb.maxs[b], MAX_WORLD_COORD, MAX_WORLD_COORD, MAX_WORLD_COORD);
            ecb.big[ecb.numBig++] = b;
            continue;
        }
        {
            double cells = EC_BGridCells(ecb.mins[b], ecb.maxs[b], lo, hi);
            if (cells < 1.0)
                continue;  // empty box: no volume to stand in the way
            if (cells > EC_BGRID_MAXCELLS || ecb.num + cells > EC_BGRID_MAXENTRIES) {
                ecb.big[ecb.numBig++] = b;
                continue;
            }
        }
        for (x = lo[0]; x <= hi[0]; x++)
            for (y = lo[1]; y <= hi[1]; y++)
                for (z = lo[2]; z <= hi[2]; z++) {
                    unsigned h = EC_BGridHash(x, y, z);
                    EC_GROW(ecb.brush, ecb.num, ecb.maxBrush, 1);
                    EC_GROW(ecb.next, ecb.num, ecb.max, 1);
                    if (!ecb.next || !ecb.brush) {
                        EC_FREE(ecb.stamp);  // out of memory: nothing gathered, see EC_GatherFree
                        return;
                    }
                    ecb.next[ecb.num] = (int)h;  // its cell, until the buckets are made below
                    ecb.brush[ecb.num++] = b;
                }
    }
    // as many buckets as entries: with a fixed few, a map of many large brushes (distantscreams: 3.5 million
    // entries) walked hundreds of entries of other cells for every cell of every query, ten seconds of the load
    for (hashSize = EC_BGRID_HASH; hashSize < (unsigned)ecb.num && hashSize < EC_BGRID_MAXHASH; hashSize <<= 1) {
    }
    ecb.head = malloc(hashSize * sizeof(int));
    if (!ecb.head) {
        EC_FREE(ecb.stamp);  // out of memory: nothing gathered, see EC_GatherFree
        return;
    }
    ecb.hashMask = hashSize - 1;
    Com_Memset(ecb.head, -1, hashSize * sizeof(int));
    for (i = 0; i < ecb.num; i++) {
        unsigned h = (unsigned)ecb.next[i] & ecb.hashMask;
        ecb.next[i] = ecb.head[h];
        ecb.head[h] = i;
    }
}

static void EC_FreeBrushGrid(void) {
    EC_FREE(ecb.head);
    EC_FREE(ecb.next);
    EC_FREE(ecb.brush);
    EC_FREE(ecb.mins);
    EC_FREE(ecb.maxs);
    EC_FREE(ecb.stamp);
    EC_FREE(ecb.big);
    ecb.num = ecb.max = ecb.maxBrush = ecb.numBig = 0;
    EC_FREE(ecf.tri);
    EC_FREE(ecf.brush);
    EC_FREE(ecf.iv);
    ecf.maxTris = ecf.maxBrushes = ecf.maxIv = 0;
}

static qboolean EC_BoxesTouch(const vec3_t amins, const vec3_t amaxs, const vec3_t bmins, const vec3_t bmaxs) {
    return amins[0] <= bmaxs[0] && amaxs[0] >= bmins[0] && amins[1] <= bmaxs[1] && amaxs[1] >= bmins[1] && amins[2] <= bmaxs[2] && amaxs[2] >= bmins[2];
}

// the face's triangles and the solid brushes around one side of a stretch, as deep as depth
// the solid brushes whose box touches the box, into ecf.brush (ecf.failed when out of memory)
static void EC_BrushesInBox(const vec3_t mins, const vec3_t maxs) {
    int k, lo[3], hi[3], x, y, z;

    ecf.numBrushes = 0;
    if (!ecb.stamp) {
        ecf.failed = qtrue;  // no grid: the free depth is not known
        return;
    }
    ecb.curStamp++;
    for (k = 0; k < ecb.numBig; k++) {
        int b = ecb.big[k];
        if (!EC_BoxesTouch(mins, maxs, ecb.mins[b], ecb.maxs[b]))
            continue;
        EC_GROW(ecf.brush, ecf.numBrushes, ecf.maxBrushes, 1);
        if (!ecf.brush) {
            ecf.failed = qtrue;
            return;
        }
        ecf.brush[ecf.numBrushes++] = b;
    }
    if (EC_BGridCells(mins, maxs, lo, hi) > EC_GRID_MAXQUERY) {
        // a box over too many cells: every brush, once
        for (k = 0; k < ec.numBrushes; k++) {
            if (!ec.brushSolid[k] || !EC_BoxesTouch(mins, maxs, ecb.mins[k], ecb.maxs[k]))
                continue;
            EC_GROW(ecf.brush, ecf.numBrushes, ecf.maxBrushes, 1);
            if (!ecf.brush) {
                ecf.failed = qtrue;
                return;
            }
            ecf.brush[ecf.numBrushes++] = k;
        }
        return;
    }
    for (x = lo[0]; x <= hi[0]; x++)
        for (y = lo[1]; y <= hi[1]; y++)
            for (z = lo[2]; z <= hi[2]; z++) {
                int n;
                for (n = ecb.head[EC_BGridHash(x, y, z) & ecb.hashMask]; n >= 0; n = ecb.next[n]) {
                    int b = ecb.brush[n];
                    if (ecb.stamp[b] == ecb.curStamp)
                        continue;
                    ecb.stamp[b] = ecb.curStamp;
                    if (!EC_BoxesTouch(mins, maxs, ecb.mins[b], ecb.maxs[b]))
                        continue;
                    EC_GROW(ecf.brush, ecf.numBrushes, ecf.maxBrushes, 1);
                    if (!ecf.brush) {
                        ecf.failed = qtrue;
                        return;
                    }
                    ecf.brush[ecf.numBrushes++] = b;
                }
            }
}

/*
Inner hulls: every solid brush within reach of a chipped stretch gets its
own convex hull drawn inside it, its sides moved in to clear the chips, a
quarter unit where nothing is chipped.  What a chip takes away is no farther
from one face's plane than the cut goes along the other face (the sunk
middle row included: it never passes a cut line), so moving one of the
edge's two planes in by the other face's deepest cut keeps the hull clear
of it; the plane that needs the least.  The sides come from
the brush planes, so the ones the map compiler took out (covered by a
neighbour) are there too.  Strictly inside the solid, the hull shows only
where a ray gets into a brush through a chip: a crack, a grazing view, the
top of a block that the chipped brush above used to hide.  It shows wall,
never what is behind it.
*/
#define EC_HULL_MARGIN 0.25f

static float* ec_hullInset;  // per brush side (ec.bsides)
static ecWinding_t ec_hullW[EC_MAX_BRUSH_SIDES];
static int ec_hullWs[EC_MAX_BRUSH_SIDES];
static int* ec_hullSurf;     // per brush: the surface its hull is drawn with, -1 none
static int* ec_hullPartner;  // per brush: a surface of a chipped stretch next to it

// a surface the brush's own sides draw with, -1 when every side is hidden
static int EC_BrushSurface(int b) {
    const dbrush_t* brush = &ec.brushes[b];
    int first = ec.brushFirstSide[b], i;

    if (first < 0)
        return -1;
    for (i = 0; i < brush->numSides; i++) {
        const ecSide_t* side = &ec.bsides[first + i];
        if (side->numCand > 0)
            return ec.cands[side->firstCand];
    }
    return -1;
}

static int EC_EdgeSurface(const ecEdge_t* e) {
    int j;
    for (j = 0; j < 2; j++) {
        const ecSide_t* side = &ec.bsides[e->side[j]];
        if (side->numCand > 0)
            return ec.cands[side->firstCand];
    }
    return -1;
}

// the inner hull of a brush, side by side; returns how many sides have a winding
static int EC_HullSides(int b, ecWinding_t* out, int maxOut, int* outSide) {
    const dbrush_t* brush = &ec.brushes[b];
    int first = ec.brushFirstSide[b], i, j, n = 0;

    for (i = 0; i < brush->numSides && n < maxOut; i++) {
        const ecSide_t* side = &ec.bsides[first + i];
        ecWinding_t* w = &out[n];

        EC_BaseWinding(side->normal, side->dist - ec_hullInset[first + i], w);
        for (j = 0; j < brush->numSides && w->n >= 3; j++) {
            const ecSide_t* o = &ec.bsides[first + j];
            if (j == i || o->planeNum == side->planeNum)
                continue;
            EC_ClipWinding(w, o->normal, o->dist - ec_hullInset[first + j]);
        }
        if (w->n >= 3) {
            outSide[n] = first + i;
            n++;
        }
    }
    return n;
}

/*
A hull may only be where the brush hides it.  Not in a brush with a sky side
(the sky is drawn at infinity: the hull would cover it, its texture smeared
across the whole brush), nor in one that can be seen through (glass, grates,
portals).  A brush of nodraw sides only (caulk, an invisible blocker) hides
nothing either, unless every side of it is against solid or the void outside
the map.
*/
static byte* ec_hullOk;  // per brush: 0 unknown, 1 may have a hull, 2 may not

static qboolean EC_HullOk(int b) {
    if (!ec_hullOk[b]) {
        int look = EC_BrushLook(b), ok = !(look & (EC_LOOK_SKY | EC_LOOK_CLEAR));

        if (ok && !(look & EC_LOOK_SHOWS)) {
            const dbrush_t* brush = &ec.brushes[b];
            int first = ec.brushFirstSide[b], i, k;

            for (i = 0; i < brush->numSides && ok; i++) {
                const ecSide_t* side = &ec.bsides[first + i];
                vec3_t c = {0.0f, 0.0f, 0.0f};

                if (!side->numPts)
                    continue;
                for (k = 0; k < side->numPts; k++)
                    VectorAdd(c, ec.pts[side->firstPt + k], c);
                VectorScale(c, 1.0f / side->numPts, c);
                VectorMA(c, 1.0f, side->normal, c);
                if (EC_PointOpen(c))
                    ok = 0;
            }
        }
        ec_hullOk[b] = ok ? 1 : 2;
        if (!ok && (r_edgeChipDebug->integer & 1)) {
            const ecSide_t* s0 = &ec.bsides[ec.brushFirstSide[b]];
            vec3_t mins, maxs;
            int i;
            ClearBounds(mins, maxs);
            for (i = 0; i < ec.brushes[b].numSides; i++) {
                if (!s0[i].numPts)
                    continue;
                AddPointToBounds(s0[i].mins, mins, maxs);
                AddPointToBounds(s0[i].maxs, mins, maxs);
            }
            ri.Printf(PRINT_ALL, "edgechip: no hull in brush %d (%s) %.0f %.0f %.0f .. %.0f %.0f %.0f\n", b,
                      (look & EC_LOOK_SKY) ? "sky" : (look & EC_LOOK_CLEAR) ? "see-through" : "nodraw, exposed", mins[0], mins[1], mins[2], maxs[0],
                      maxs[1], maxs[2]);
        }
    }
    return ec_hullOk[b] == 1;
}

// after EC_FindEdges, with the brush grid: which brushes get a hull, how far in each side goes
static void EC_MarkHulls(void) {
    int e, b, k, i, numDropped = 0, numSky = 0;

    ec_hullInset = malloc((ec.numBSides + 1) * sizeof(float));
    ec_hullSurf = malloc((ec.numBrushes + 1) * sizeof(int));
    ec_hullPartner = malloc((ec.numBrushes + 1) * sizeof(int));
    ec_hullOk = calloc(ec.numBrushes + 1, 1);
    if (!ec_hullInset || !ec_hullSurf || !ec_hullPartner || !ec_hullOk) {
        // out of memory: no hulls, no chips
        EC_FREE(ec_hullInset);
        EC_FREE(ec_hullSurf);
        EC_FREE(ec_hullPartner);
        EC_FREE(ec_hullOk);
        for (e = 0; e < ec.numEdges; e++)
            ec.edges[e].dropped = 1;
        return;
    }
    for (i = 0; i < ec.numBSides; i++)
        ec_hullInset[i] = EC_HULL_MARGIN;
    for (b = 0; b < ec.numBrushes; b++)
        ec_hullSurf[b] = ec_hullPartner[b] = -1;

    for (e = 0; e < ec.numEdges; e++) {
        const ecEdge_t* E = &ec.edges[e];
        float deep = MAX(E->vmax[0], E->vmax[1]), reach = deep + 2.0f;
        // one of the edge's planes, the one that needs the least: in by the other face's deepest cut
        int nearSide = (E->vmax[1] <= E->vmax[0]) ? 0 : 1;
        int pn = ec.bsides[E->side[nearSide]].planeNum;
        float inset = E->vmax[nearSide ^ 1] + EC_HULL_MARGIN;
        vec3_t mins, maxs, p;

        ClearBounds(mins, maxs);
        VectorMA(E->org, E->ua, E->dir, p);
        AddPointToBounds(p, mins, maxs);
        VectorMA(E->org, E->ub, E->dir, p);
        AddPointToBounds(p, mins, maxs);
        for (k = 0; k < 3; k++) {
            mins[k] -= reach;
            maxs[k] += reach;
        }
        EC_BrushesInBox(mins, maxs);
        if (ecf.failed) {
            ec.edges[e].dropped = 1;
            continue;
        }
        for (k = 0; k < ecf.numBrushes; k++) {
            const dbrush_t* brush;
            int first;

            b = ecf.brush[k];
            first = ec.brushFirstSide[b];
            if (first < 0 || !ec.brushSolid[b])
                continue;
            brush = &ec.brushes[b];
            if (!(r_edgeChipDebug->integer & 32) && !EC_HullOk(b)) {
                // no hull here: a stretch of this brush, or one on its plane, would show what is behind it
                if (b == ec.bsides[E->side[0]].brush || b == ec.bsides[E->side[1]].brush) {
                    numSky += !ec.edges[e].dropped;
                    ec.edges[e].dropped = 1;
                } else {
                    for (i = 0; i < brush->numSides; i++) {
                        if (ec.bsides[first + i].planeNum == pn && !ec.edges[e].dropped) {
                            ec.edges[e].dropped = 1;
                            numSky++;
                        }
                    }
                }
                continue;
            }
            if (ec_hullSurf[b] < 0) {
                ec_hullSurf[b] = EC_BrushSurface(b);
                if (ec_hullSurf[b] < 0)
                    ec_hullSurf[b] = EC_EdgeSurface(E);  // all of it hidden: drawn with the chipped face's look
                ec_hullPartner[b] = EC_EdgeSurface(E);
            }
            // the sides on the stretch's planes (its own brush, or one overlapping it) clear the chip
            for (i = 0; i < brush->numSides; i++) {
                if (ec.bsides[first + i].planeNum == pn)
                    ec_hullInset[first + i] = MAX(ec_hullInset[first + i], inset);
            }
        }
    }

    // a hull that comes out empty (a brush thinner than its chips): its stretches stay plain
    for (b = 0; b < ec.numBrushes; b++) {
        if (ec_hullSurf[b] < 0)
            continue;
        if (EC_HullSides(b, ec_hullW, ARRAY_LEN(ec_hullW), ec_hullWs) >= 4)
            continue;
        ec_hullSurf[b] = -1;
        for (e = 0; e < ec.numEdges; e++) {
            if (ec.bsides[ec.edges[e].side[0]].brush == b && !ec.edges[e].dropped) {
                ec.edges[e].dropped = 1;
                numDropped++;
            }
        }
    }
    ec.numHullDropped = numDropped;
    ec.numHullUnsafe = numSky;
}

static void EC_GatherFree(const ecEdge_t* e, int j, float depth) {
    const ecSide_t* side = &ec.bsides[e->side[j]];
    vec3_t mins, maxs, p;
    int c, i, k;

    ClearBounds(mins, maxs);
    for (k = 0; k < 2; k++) {
        VectorMA(e->org, k ? e->ub : e->ua, e->dir, p);
        AddPointToBounds(p, mins, maxs);
        VectorMA(p, depth, e->t[j], p);
        AddPointToBounds(p, mins, maxs);
        VectorMA(p, 0.5f, e->n[j], p);
        AddPointToBounds(p, mins, maxs);
        VectorMA(p, -depth, e->t[j], p);
        AddPointToBounds(p, mins, maxs);
    }
    for (k = 0; k < 3; k++) {
        mins[k] -= 0.25f;
        maxs[k] += 0.25f;
    }

    ecf.numTris = 0;
    ecf.failed = qfalse;
    for (c = 0; c < side->numCand; c++) {
        msurface_t* surf = &ec.w->surfaces[ec.cands[side->firstCand + c]];
        srfBspSurface_t* cv = (srfBspSurface_t*)surf->data;

        if (!EC_BoxesTouch(mins, maxs, surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]))
            continue;
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            const float* a = cv->verts[cv->indexes[i]].xyz;
            const float* b = cv->verts[cv->indexes[i + 1]].xyz;
            const float* d = cv->verts[cv->indexes[i + 2]].xyz;
            for (k = 0; k < 3; k++) {
                if (MAX(MAX(a[k], b[k]), d[k]) < mins[k] || MIN(MIN(a[k], b[k]), d[k]) > maxs[k])
                    break;
            }
            if (k < 3)
                continue;
            EC_GROW(ecf.tri, ecf.numTris * 3, ecf.maxTris, 3);
            if (!ecf.tri) {
                ecf.failed = qtrue;
                return;
            }
            ecf.tri[3 * ecf.numTris] = a;
            ecf.tri[3 * ecf.numTris + 1] = b;
            ecf.tri[3 * ecf.numTris + 2] = d;
            ecf.numTris++;
        }
    }

    EC_BrushesInBox(mins, maxs);
}

static float EC_FreeDepth(const ecEdge_t* e, int j, float u, float dmax) {
    const ecSide_t* side = &ec.bsides[e->side[j]];
    const float* t = e->t[j];
    vec3_t p, q;
    float freeCov = 0.0f, freeSolid = dmax + EC_FREE_STEP, at;
    int a0, a1, i, k, numIv = 0;

    VectorMA(e->org, u, e->dir, p);
    EC_PlaneAxes(side->normal, &a0, &a1);

    // drawn: the part of the ray [0, dmax] each triangle covers, joined from 0 on
    if (ecf.numTris > ecf.maxIv) {
        EC_FREE(ecf.iv);
        ecf.maxIv = ecf.numTris * 2;
        ecf.iv = malloc(ecf.maxIv * sizeof(*ecf.iv));
        if (!ecf.iv) {
            ecf.maxIv = 0;
            return 0.0f;
        }
    }
    for (i = 0; i < ecf.numTris; i++) {
        const float** c = &ecf.tri[3 * i];
        float area = (c[1][a0] - c[0][a0]) * (c[2][a1] - c[0][a1]) - (c[2][a0] - c[0][a0]) * (c[1][a1] - c[0][a1]);
        float lo = 0.0f, hi = dmax + EC_FREE_STEP;

        if (fabs(area) < 1e-6f)
            continue;
        for (k = 0; k < 3 && lo <= hi; k++) {
            const float* A = c[k];
            const float* B = c[(k + 1) % 3];
            float ex = B[a0] - A[a0], ey = B[a1] - A[a1], el = sqrt(ex * ex + ey * ey);
            // inside: on the triangle's side of the edge, within a thousandth of a unit
            float f0 = (area > 0.0f ? 1.0f : -1.0f) * (ex * (p[a1] - A[a1]) - ey * (p[a0] - A[a0]));
            float f1 = (area > 0.0f ? 1.0f : -1.0f) * (ex * t[a1] - ey * t[a0]);
            float tol = -0.001f * el;

            if (fabs(f1) < 1e-9f) {
                if (f0 < tol)
                    hi = -1.0f;
            } else if (f1 > 0.0f) {
                lo = MAX(lo, (tol - f0) / f1);
            } else {
                hi = MIN(hi, (tol - f0) / f1);
            }
        }
        if (lo <= hi) {
            ecf.iv[numIv][0] = lo;
            ecf.iv[numIv][1] = hi;
            numIv++;
        }
    }
    qsort(ecf.iv, numIv, sizeof(ecf.iv[0]), EC_IntervalCmp);
    for (i = 0, at = 0.0f; i < numIv && ecf.iv[i][0] <= at + 0.0001f; i++)
        at = MAX(at, ecf.iv[i][1]);
    freeCov = at;

    // solid: where the ray just above the face first goes 0.05 into a brush
    VectorMA(p, 0.3f, e->n[j], q);
    for (i = 0; i < ecf.numBrushes; i++) {
        const dbrush_t* brush = &ec.brushes[ecf.brush[i]];
        float lo = 0.0f, hi = freeSolid;

        for (k = 0; k < brush->numSides && lo <= hi; k++) {
            const cplane_t* pl = &ec.w->planes[ec.sides[brush->firstSide + k].planeNum];
            float d0 = DotProduct(q, pl->normal) - pl->dist + 0.05f, d1 = DotProduct(t, pl->normal);

            if (fabs(d1) < 1e-9f) {
                if (d0 > 0.0f)
                    hi = -1.0f;
            } else if (d1 > 0.0f) {
                hi = MIN(hi, -d0 / d1);
            } else {
                lo = MAX(lo, -d0 / d1);
            }
        }
        if (lo <= hi)
            freeSolid = MIN(freeSolid, lo);
    }

    return MAX(MIN(freeCov, freeSolid), 0.0f);
}

static float* ec_free[2];
static int ec_maxFree;

/*
Stretches that go on: two brushes in a row share the line of an edge and its
two faces, and each has its own stretch.  Tapered to nothing where they meet,
the pair would show a pinch at every joint, so there the profile runs
through: both follow the same noise along the line (uw, the seed of the
line) and the samples at the joint are made the same (EC_JoinRuns).  The
joints are found in a first pass over the edges, which the second repeats.
*/
typedef struct {
    vec3_t p, dir, n[2];
} ecJoint_t;

typedef struct {
    ecEdge_t proto;
    float ra, rb, dmax[2];
} ecRun_t;

static ecRun_t* ec_runs;  // the open stretches as the first pass found them, for the second
static int ec_numRuns, ec_maxRuns;

static ecJoint_t* ec_joints;
static int ec_numJoints, ec_maxJoints;
static qboolean ec_jointPass;  // the first pass: only the stretches' ends matter

static qboolean EC_SameFaces(const vec3_t a0, const vec3_t a1, const vec3_t b0, const vec3_t b1, qboolean* swapped) {
    if (DotProduct(a0, b0) > 0.9999f && DotProduct(a1, b1) > 0.9999f) {
        *swapped = qfalse;
        return qtrue;
    }
    if (DotProduct(a0, b1) > 0.9999f && DotProduct(a1, b0) > 0.9999f) {
        *swapped = qtrue;
        return qtrue;
    }
    return qfalse;
}

static qboolean EC_JointAt(const ecEdge_t* e, const vec3_t p) {
    int i;
    qboolean swapped;

    for (i = 0; i < ec_numJoints; i++) {
        const ecJoint_t* j = &ec_joints[i];
        if (DistanceSquared(j->p, p) < 0.05f * 0.05f && fabs(DotProduct(j->dir, e->dir)) > 0.9999f && EC_SameFaces(j->n[0], j->n[1], e->n[0], e->n[1], &swapped))
            return qtrue;
    }
    return qfalse;
}

// the ends of two stretches that meet on one line with the same faces, one going each way: which[] 0 = ua, 1 = ub
static qboolean EC_StretchesMeet(const ecEdge_t* A, const ecEdge_t* B, int which[2], qboolean* swapped, vec3_t at) {
    int ia, ib;

    if (fabs(DotProduct(A->dir, B->dir)) < 0.9999f || !EC_SameFaces(A->n[0], A->n[1], B->n[0], B->n[1], swapped))
        return qfalse;
    for (ia = 0; ia < 2; ia++) {
        for (ib = 0; ib < 2; ib++) {
            vec3_t pa, pb, oa, ob;

            VectorMA(A->org, ia ? A->ub : A->ua, A->dir, pa);
            VectorMA(B->org, ib ? B->ub : B->ua, B->dir, pb);
            if (DistanceSquared(pa, pb) > 0.02f * 0.02f)
                continue;
            VectorMA(A->org, ia ? A->ua : A->ub, A->dir, oa);
            VectorMA(B->org, ib ? B->ua : B->ub, B->dir, ob);
            VectorSubtract(oa, pa, oa);
            VectorSubtract(ob, pa, ob);
            if (DotProduct(oa, ob) >= 0.0f)
                continue;  // side by side (overlapping brushes), not in a row
            which[0] = ia;
            which[1] = ib;
            VectorCopy(pa, at);
            return qtrue;
        }
    }
    return qfalse;
}

static qboolean EC_JointBlocked(const ecEdge_t* e, const vec3_t p, float reach);
static void EC_FindRimJoints(void);
static int EC_JoinRims(void);
static qboolean EC_RimStartsAt(const ecEdge_t* A, const vec3_t pa, int wa);

// surfaces EC_JointBlocked does not look at: the curves a stretch goes on between
static const int* ec_blockSkip;
static int ec_numBlockSkip;

static void EC_FindJoints(void) {
    int a, b, which[2];
    qboolean swapped;
    vec3_t at;

    ec_numJoints = 0;
    for (a = 0; a < ec.numEdges; a++) {
        for (b = a + 1; b < ec.numEdges; b++) {
            ecJoint_t* j;

            if (!EC_StretchesMeet(&ec.edges[a], &ec.edges[b], which, &swapped, at))
                continue;
            if (EC_JointBlocked(&ec.edges[a], at, 8.0f * ec.depthScale + 1.0f))
                continue;
            EC_GROW(ec_joints, ec_numJoints, ec_maxJoints, 1);
            if (!ec_joints) {
                ec_numJoints = ec_maxJoints = 0;
                return;
            }
            j = &ec_joints[ec_numJoints++];
            VectorCopy(at, j->p);
            VectorCopy(ec.edges[a].dir, j->dir);
            VectorCopy(ec.edges[a].n[0], j->n[0]);
            VectorCopy(ec.edges[a].n[1], j->n[1]);
        }
    }
    EC_FindRimJoints();
}

// the two stretches of a joint end in the same cut: the shallower of the two, on each face and row
static int EC_JoinRuns(void) {
    int a, b, s, which[2], joined = 0;
    qboolean swapped;
    vec3_t at;

    for (a = 0; a < ec.numEdges; a++) {
        for (b = a + 1; b < ec.numEdges; b++) {
            ecEdge_t* A = &ec.edges[a];
            ecEdge_t* B = &ec.edges[b];
            int sa, sb;
            float* ra[2];
            float* rb[2];

            if (!EC_StretchesMeet(A, B, which, &swapped, at))
                continue;
            sa = A->firstSample + (which[0] ? A->numSamples - 1 : 0);
            sb = B->firstSample + (which[1] ? B->numSamples - 1 : 0);
            if (!A->join[which[0]] || !B->join[which[1]]) {
                // a joint something else touches: both close there
                for (s = 0; s < 2; s++)
                    ec.sd[s][sa] = ec.sd[s][sb] = 0.0f;
                ec.sr[sa] = ec.sr2[sa] = ec.sr[sb] = ec.sr2[sb] = 0.0f;
                continue;
            }
            for (s = 0; s < 2; s++) {
                float d = MIN(ec.sd[s][sa], ec.sd[swapped ? s ^ 1 : s][sb]);
                ec.sd[s][sa] = ec.sd[swapped ? s ^ 1 : s][sb] = d;
            }
            // a face held back to nothing there: no cut to carry through
            if (ec.sd[0][sa] < 0.05f || ec.sd[1][sa] < 0.05f) {
                for (s = 0; s < 2; s++)
                    ec.sd[s][sa] = ec.sd[s][sb] = 0.0f;
                ec.sr[sa] = ec.sr2[sa] = ec.sr[sb] = ec.sr2[sb] = 0.0f;
                continue;
            }
            // the rows between count from the first face: the other way round in a stretch with its faces swapped
            ra[0] = &ec.sr[sa];
            ra[1] = &ec.sr2[sa];
            rb[0] = swapped ? &ec.sr2[sb] : &ec.sr[sb];
            rb[1] = swapped ? &ec.sr[sb] : &ec.sr2[sb];
            for (s = 0; s < 2; s++) {
                float d = MIN(*ra[s], *rb[s]);
                *ra[s] = *rb[s] = d;
            }
            joined++;
            if (r_edgeChipDebug->integer & 1)
                ri.Printf(PRINT_ALL, "edgechip: joint at (%.1f %.1f %.1f) dir (%.2f %.2f %.2f), cut %.2f %.2f deep\n", at[0], at[1], at[2], A->dir[0], A->dir[1], A->dir[2],
                          ec.sd[0][sa], ec.sd[1][sa]);
        }
    }
    return joined;
}

static void EC_AddRun(const ecEdge_t* proto, float ua, float ub, const float dmax[2]) {
    ecEdge_t* e;
    int n, k, s, m, numFree, held;
    float step = (ec.level >= 2) ? 2.0f : 4.0f;
    float cell = (ec.level >= 2) ? 20.0f : 28.0f;
    float chipChance = (ec.level >= 2) ? 0.5f : 0.35f;

    if (ec.numEdges >= EC_MAX_EDGES)
        return;

    n = (int)ceil((ub - ua) / step);
    if (n < 2)
        n = 2;

    EC_GROW(ec.edges, ec.numEdges, ec.maxEdges, 1);
    e = &ec.edges[ec.numEdges++];
    *e = *proto;
    e->ua = ua;
    e->ub = ub;
    e->vmax[0] = e->vmax[1] = 0.0f;
    for (k = 0; k < 2; k++) {
        vec3_t end;
        VectorMA(e->org, k ? ub : ua, e->dir, end);
        e->join[k] = !ec_jointPass && EC_JointAt(e, end);
    }
    if (ec_jointPass) {
        // only where the stretch runs matters yet
        e->firstSample = ec.numSamples;
        e->numSamples = 0;
        return;
    }

    // all sample arrays grow together
    if (ec.numSamples + n + 1 > ec.maxSamples) {
        int newMax = ec.maxSamples ? ec.maxSamples * 2 : 4096;
        float* arrays[5];
        float** dst[5];
        int a;

        while (newMax < ec.numSamples + n + 1)
            newMax *= 2;
        dst[0] = &ec.su;
        dst[1] = &ec.sd[0];
        dst[2] = &ec.sd[1];
        dst[3] = &ec.sr;
        dst[4] = &ec.sr2;
        for (a = 0; a < 5; a++) {
            arrays[a] = malloc(newMax * sizeof(float));
            if (*dst[a]) {
                Com_Memcpy(arrays[a], *dst[a], ec.numSamples * sizeof(float));
                free(*dst[a]);
            }
            *dst[a] = arrays[a];
        }
        ec.maxSamples = newMax;
    }

    e->firstSample = ec.numSamples;
    e->numSamples = n + 1;

    // the profiles as the noise makes them
    for (k = 0; k <= n; k++) {
        float u = ua + (ub - ua) * (float)k / (float)n;
        float taper = (e->join[0] ? 1.0f : EC_Smooth((u - ua) / EC_TAPER)) * (e->join[1] ? 1.0f : EC_Smooth((ub - u) / EC_TAPER));
        float chip = 0.0f, chipSide[2] = {1.0f, 1.0f};
        float uw = e->uw0 + e->uwSign * u;  // along the line: the same in every stretch on it
        int c, c0 = (int)floor(uw / cell);
        int ki = (int)floor(uw / step + 0.5f);  // stable index along the line
        int si = e->firstSample + k;

        for (c = c0 - 1; c <= c0 + 1; c++) {
            float center, halfw, depth, x;

            if (EC_Rand(e->seed + 99, c) >= chipChance)
                continue;
            center = ((float)c + 0.2f + 0.6f * EC_Rand(e->seed + 101, c)) * cell;
            halfw = 3.0f + 6.0f * EC_Rand(e->seed + 103, c);
            depth = 2.5f + 4.0f * EC_Rand(e->seed + 107, c);
            x = fabs(uw - center) / halfw;
            if (x >= 1.0f)
                continue;
            depth *= (1.0f - x * x) * (0.75f + 0.5f * EC_Rand(e->seed + 109, ki));
            if (depth > chip) {
                chip = depth;
                chipSide[0] = 0.45f + 0.8f * EC_Rand(e->seed + 113, c);
                chipSide[1] = 0.45f + 0.8f * EC_Rand(e->seed + 127, c);
            }
        }

        ec.su[si] = u;
        for (s = 0; s < 2; s++) {
            int ls = s ^ e->flipS;  // the face in the line's order
            float base = 0.9f + 2.6f * EC_Noise(e->seed + 11 * ls + 1, uw / 9.0f) + 0.8f * (EC_Rand(e->seed + 17 * ls + 3, ki) - 0.5f);
            qboolean closed = (k == 0 && !e->join[0]) || (k == n && !e->join[1]);
            ec.sd[s][si] = closed ? 0.0f : MIN((MAX(base, 0.6f) + chip * chipSide[ls]) * ec.depthScale, dmax[s]) * taper;
        }
        ec.sr[si] = chip * taper;  // for the rows between, below
    }
    ec.numSamples += n + 1;

    /*
    How far each face is free, every unit along the stretch, as deep as the
    profile around there goes.  The line between two samples is straight, so
    what is free around both neighbours bounds a sample.
    */
    numFree = (int)ceil(ub - ua) + 1;
    if (numFree > ec_maxFree) {
        for (s = 0; s < 2; s++) {
            EC_FREE(ec_free[s]);
            ec_free[s] = malloc(numFree * sizeof(float));
        }
        ec_maxFree = numFree;
    }
    if (!ec_free[0] || !ec_free[1]) {
        ec_maxFree = 0;
        ec.numSamples -= n + 1;
        ec.numEdges--;
        return;
    }
    for (s = 0; s < 2; s++) {
        float maxNeed = 0.0f;
        int k0 = 0;

        for (k = 0; k <= n; k++)
            maxNeed = MAX(maxNeed, ec.sd[s][e->firstSample + k]);
        if (maxNeed > 0.0f)
            EC_GatherFree(e, s, maxNeed + 0.25f + EC_FREE_STEP);
        for (m = 0; m < numFree; m++) {
            float u = MIN(ua + (float)m, ub);
            float need = 0.0f;

            // the samples within reach, in order along the stretch
            while (k0 <= n && ec.su[e->firstSample + k0] < u - step - 2.0f)
                k0++;
            for (k = k0; k <= n && ec.su[e->firstSample + k] <= u + step + 2.0f; k++)
                need = MAX(need, ec.sd[s][e->firstSample + k]);
            ec_free[s][m] = (need > 0.0f) ? (ecf.failed ? 0.0f : EC_FreeDepth(e, s, u, need + 0.25f)) : 1e9f;
        }
    }

    for (k = 0, held = 0; k <= n; k++) {
        int si = e->firstSample + k;
        float u = ec.su[si];
        int ki = (int)floor((e->uw0 + e->uwSign * u) / step + 0.5f);
        float chipTaper = ec.sr[si];

        for (s = 0; s < 2; s++) {
            float freeDepth = 1e9f;
            int m0 = (int)floor(u - ua - step) - 1, m1 = (int)ceil(u - ua + step) + 1;

            for (m = MAX(m0, 0); m <= MIN(m1, numFree - 1); m++)
                freeDepth = MIN(freeDepth, ec_free[s][m] - 0.25f);
            if (ec.sd[s][si] > freeDepth) {
                ec.sd[s][si] = MAX(freeDepth, 0.0f);
                ec.numSamplesClamped++;
                held++;
            }

            /*
            Inside its own brush: towards a side of the brush the cut moves
            to (a wedge's tip), the cut point keeps twice its depth and half
            a unit from that side, so the chamfer cannot come out through
            it, nor meet the chip of an edge of that side.
            */
            {
                const ecSide_t* es = &ec.bsides[e->side[s]];
                const dbrush_t* brush = &ec.brushes[es->brush];
                vec3_t p;
                int j;

                VectorMA(e->org, u, e->dir, p);
                for (j = 0; j < brush->numSides; j++) {
                    int pn = ec.sides[brush->firstSide + j].planeNum;
                    const cplane_t* pl = &ec.w->planes[pn];
                    float f0, g, dmax;

                    if (pn == ec.bsides[e->side[0]].planeNum || pn == ec.bsides[e->side[1]].planeNum)
                        continue;
                    g = -DotProduct(e->t[s], pl->normal);
                    if (g > -0.05f)
                        continue;
                    f0 = pl->dist - DotProduct(p, pl->normal);
                    dmax = MAX((f0 - 0.5f) / (2.0f - g), 0.0f);
                    if (ec.sd[s][si] > dmax) {
                        ec.sd[s][si] = dmax;
                        ec.numSamplesClamped++;
                        held++;
                    }
                }
            }
            e->vmax[s] = MAX(e->vmax[s], ec.sd[s][si]);
        }

        // how far the rows between the cut lines sink into the brush
        ec.sr[si] = (0.1f + 0.4f * EC_Rand(e->seed + (e->flipS ? 137 : 131), ki)) * MIN(ec.sd[0][si], ec.sd[1][si]) + 0.25f * chipTaper * ec.depthScale;
        ec.sr2[si] = (0.1f + 0.4f * EC_Rand(e->seed + (e->flipS ? 131 : 137), ki)) * MIN(ec.sd[0][si], ec.sd[1][si]) + 0.25f * chipTaper * ec.depthScale;
    }
    if (held && (r_edgeChipDebug->integer & 1) && !ec_jointPass) {
        vec3_t a, b;
        VectorMA(e->org, ua, e->dir, a);
        VectorMA(e->org, ub, e->dir, b);
        ri.Printf(PRINT_ALL, "edgechip: stretch (%.1f %.1f %.1f) - (%.1f %.1f %.1f) held back at %d of %d depth samples (a face covered or not drawn)\n", a[0], a[1], a[2],
                  b[0], b[1], b[2], held, 2 * (n + 1));
    }

    e->vmax[0] += 0.01f;
    e->vmax[1] += 0.01f;
}

/*
Overlapping brushes give the same edge line twice: two stretches would cut
the same faces with two profiles, the deeper cut eating the cut line the
other's chamfer closes against.  A stretch only takes what no stretch along
the same line took before it.
*/
static void EC_AddRunOnce(const ecEdge_t* proto, float ua, float ub, const float dmax[2]) {
    int i;

    for (i = 0; i < ec.numEdges; i++) {
        const ecEdge_t* e = &ec.edges[i];
        vec3_t q, pa, pb;
        float d, oa, ob;

        if (fabs(DotProduct(e->dir, proto->dir)) < 0.9999f)
            continue;
        VectorSubtract(e->org, proto->org, q);
        d = DotProduct(q, proto->dir);
        if (DotProduct(q, q) - d * d > 0.05f * 0.05f)
            continue;
        VectorMA(e->org, e->ua, e->dir, pa);
        VectorMA(e->org, e->ub, e->dir, pb);
        VectorSubtract(pa, proto->org, pa);
        VectorSubtract(pb, proto->org, pb);
        oa = DotProduct(pa, proto->dir);
        ob = DotProduct(pb, proto->dir);
        if (oa > ob) {
            float t = oa;
            oa = ob;
            ob = t;
        }
        if (ob <= ua + 0.01f || oa >= ub - 0.01f)
            continue;
        ec.numEdgesOverlap++;
        if (oa - ua >= EC_MIN_RUN)
            EC_AddRunOnce(proto, ua, oa, dmax);
        if (ub - ob >= EC_MIN_RUN)
            EC_AddRunOnce(proto, ob, ub, dmax);
        return;
    }
    EC_AddRun(proto, ua, ub, dmax);
}

/*
=============================================================================
What touches an edge that is not a brush: curves and models

A curved wall or a model can end right on a brush's edge and close the wall
with it, with no brush behind.  Chipping that edge would open a slit between
the two, so the stretch of an edge that one of them touches stays plain.
=============================================================================
*/

#define EC_TGRID_CELL 32.0f
#define EC_TGRID_HASH 65536
#define EC_TOUCH_RADIUS 0.75f
#define EC_TGRID_MAXCELLS 4096.0

static struct {
    float (*tri)[9];
    int numTris, maxTris;
    int* ref;  // triangle of each grid entry
    int* next;
    int num, maxRef, max;
    int head[EC_TGRID_HASH];
    int numHeld;
} ect;

static unsigned EC_TGridHash(int x, int y, int z) {
    return EC_Hash((unsigned)x * 73856093U ^ (unsigned)y * 19349663U ^ (unsigned)z * 83492791U) & (EC_TGRID_HASH - 1);
}

static void EC_FreeTouchGrid(void) {
    EC_FREE(ect.tri);
    EC_FREE(ect.ref);
    EC_FREE(ect.next);
    ect.numTris = ect.maxTris = ect.num = ect.maxRef = ect.max = 0;
}

// the drawn triangles of the map's curves and models, in a coarse grid
static void EC_BuildTouchGrid(void) {
    int s, i, a, x, y, z;

    EC_FreeTouchGrid();
    ect.numHeld = 0;
    for (i = 0; i < EC_TGRID_HASH; i++)
        ect.head[i] = -1;

    for (s = 0; s < ec.w->numsurfaces; s++) {
        const msurface_t* surf = &ec.w->surfaces[s];
        const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
        const shader_t* sh = surf->shader;

        if (!cv || (cv->surfaceType != SF_GRID && cv->surfaceType != SF_TRIANGLES) || !cv->verts || !cv->indexes)
            continue;
        if (!sh || sh->isSky || (sh->surfaceFlags & (SURF_NODRAW | SURF_SKY)))
            continue;

        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            vec3_t mins, maxs;
            float* t;
            int lo[3], hi[3];
            double cells = 1.0;

            if (cv->indexes[i] >= (glIndex_t)cv->numVerts || cv->indexes[i + 1] >= (glIndex_t)cv->numVerts || cv->indexes[i + 2] >= (glIndex_t)cv->numVerts)
                continue;
            EC_GROW(ect.tri, ect.numTris, ect.maxTris, 1);
            if (!ect.tri) {
                EC_FreeTouchGrid();
                return;
            }
            t = ect.tri[ect.numTris];
            VectorCopy(cv->verts[cv->indexes[i]].xyz, t);
            VectorCopy(cv->verts[cv->indexes[i + 1]].xyz, t + 3);
            VectorCopy(cv->verts[cv->indexes[i + 2]].xyz, t + 6);
            ClearBounds(mins, maxs);
            AddPointToBounds(t, mins, maxs);
            AddPointToBounds(t + 3, mins, maxs);
            AddPointToBounds(t + 6, mins, maxs);
            for (a = 0; a < 3; a++) {
                float lof = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, mins[a] - EC_TOUCH_RADIUS);
                float hif = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, maxs[a] + EC_TOUCH_RADIUS);
                if (!(lof <= hif))
                    cells = 0.0;  // not a number
                lo[a] = (int)floor(lof / EC_TGRID_CELL);
                hi[a] = (int)floor(hif / EC_TGRID_CELL);
                cells *= (double)(hi[a] - lo[a] + 1);
            }
            // (never seen) a triangle as big as the map: too many cells, and it closes no slit
            if (cells < 1.0 || cells > EC_TGRID_MAXCELLS)
                continue;
            for (x = lo[0]; x <= hi[0]; x++)
                for (y = lo[1]; y <= hi[1]; y++)
                    for (z = lo[2]; z <= hi[2]; z++) {
                        unsigned h = EC_TGridHash(x, y, z);
                        EC_GROW(ect.ref, ect.num, ect.maxRef, 1);
                        EC_GROW(ect.next, ect.num, ect.max, 1);
                        if (!ect.ref || !ect.next) {
                            EC_FreeTouchGrid();
                            return;
                        }
                        ect.ref[ect.num] = ect.numTris;
                        ect.next[ect.num] = ect.head[h];
                        ect.head[h] = ect.num++;
                    }
            ect.numTris++;
        }
    }
}

// squared distance from a point to a triangle
static float EC_PointTriDist2(const vec3_t p, const float* a, const float* b, const float* c) {
    vec3_t ab, ac, ap, bp, cp, q;
    float d1, d2, d3, d4, d5, d6, va, vb, vc, v, w, denom;

    VectorSubtract(b, a, ab);
    VectorSubtract(c, a, ac);
    VectorSubtract(p, a, ap);
    d1 = DotProduct(ab, ap);
    d2 = DotProduct(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f)
        return DotProduct(ap, ap);
    VectorSubtract(p, b, bp);
    d3 = DotProduct(ab, bp);
    d4 = DotProduct(ac, bp);
    if (d3 >= 0.0f && d4 <= d3)
        return DotProduct(bp, bp);
    vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        v = (d1 - d3) != 0.0f ? d1 / (d1 - d3) : 0.0f;
        VectorMA(a, v, ab, q);
        return DistanceSquared(p, q);
    }
    VectorSubtract(p, c, cp);
    d5 = DotProduct(ab, cp);
    d6 = DotProduct(ac, cp);
    if (d6 >= 0.0f && d5 <= d6)
        return DotProduct(cp, cp);
    vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        w = (d2 - d6) != 0.0f ? d2 / (d2 - d6) : 0.0f;
        VectorMA(a, w, ac, q);
        return DistanceSquared(p, q);
    }
    va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        vec3_t bc;
        float sum = (d4 - d3) + (d5 - d6);
        w = sum != 0.0f ? (d4 - d3) / sum : 0.0f;
        VectorSubtract(c, b, bc);
        VectorMA(b, w, bc, q);
        return DistanceSquared(p, q);
    }
    denom = va + vb + vc;
    if (denom == 0.0f)
        return DotProduct(ap, ap);  // no area
    v = vb / denom;
    w = vc / denom;
    VectorMA(a, v, ab, q);
    VectorMA(q, w, ac, q);
    return DistanceSquared(p, q);
}

static qboolean EC_Touched(const vec3_t p) {
    int i;

    if (!ect.numTris)
        return qfalse;
    for (i = ect.head[EC_TGridHash((int)floor(p[0] / EC_TGRID_CELL), (int)floor(p[1] / EC_TGRID_CELL), (int)floor(p[2] / EC_TGRID_CELL))]; i >= 0; i = ect.next[i]) {
        const float* t = ect.tri[ect.ref[i]];
        if (EC_PointTriDist2(p, t, t + 3, t + 6) <= EC_TOUCH_RADIUS * EC_TOUCH_RADIUS)
            return qtrue;
    }
    return qfalse;
}

/*
Something drawn comes within reach of p that is not one of the edge's two
faces: a floor meeting the corner where two stacked brushes join, the exposed
end of the wider of the two, a wall that goes on in the plane of a face past
the edge's line.  A cut as deep at p as along the edge would leave it
hanging, so the stretches close there as they always did.
*/
static qboolean EC_JointBlocked(const ecEdge_t* e, const vec3_t p, float reach) {
    int sn, i, k, a;

    for (sn = 0; sn < ec.w->numsurfaces; sn++) {
        const msurface_t* surf = &ec.w->surfaces[sn];
        const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
        const shader_t* sh = surf->shader;

        if (!cv || (cv->surfaceType != SF_GRID && cv->surfaceType != SF_TRIANGLES && cv->surfaceType != SF_FACE) || !cv->verts || !cv->indexes)
            continue;
        if (!sh || sh->isSky || (sh->surfaceFlags & (SURF_NODRAW | SURF_SKY)))
            continue;
        for (a = 0; a < 3; a++) {
            if (p[a] < surf->cullinfo.bounds[0][a] - reach || p[a] > surf->cullinfo.bounds[1][a] + reach)
                break;
        }
        if (a < 3)
            continue;
        for (a = 0; a < ec_numBlockSkip && ec_blockSkip[a] != sn; a++)
            ;
        if (a < ec_numBlockSkip)
            continue;
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            const float* t[3];
            qboolean on[2] = {qtrue, qtrue};

            if (cv->indexes[i] >= (glIndex_t)cv->numVerts || cv->indexes[i + 1] >= (glIndex_t)cv->numVerts || cv->indexes[i + 2] >= (glIndex_t)cv->numVerts)
                continue;
            for (k = 0; k < 3; k++)
                t[k] = cv->verts[cv->indexes[i + k]].xyz;
            if (EC_PointTriDist2(p, t[0], t[1], t[2]) > reach * reach)
                continue;
            for (k = 0; k < 3; k++) {
                vec3_t d;
                int j;
                VectorSubtract(t[k], p, d);
                for (j = 0; j < 2; j++) {
                    // on the face's plane, and on the face's side of the edge
                    if (fabs(DotProduct(d, e->n[j])) > 0.1f || DotProduct(d, e->t[j]) < -0.1f)
                        on[j] = qfalse;
                }
            }
            if (!on[0] && !on[1]) {
                /*
                Towards a curved rim the block's own end face is there, drawn
                though the curves hide it: it lies across the edge at p and
                closes the end of the stretch's notch like a lid.
                */
                if (ec_blockSkip && cv->surfaceType == SF_FACE && ec.surfOk[sn]) {
                    for (k = 0; k < 3; k++) {
                        vec3_t d;
                        VectorSubtract(t[k], p, d);
                        if (fabs(DotProduct(d, e->dir)) > 0.1f)
                            break;
                    }
                    if (k == 3)
                        continue;
                }
                return qtrue;
            }
        }
    }
    return qfalse;
}

// some curve or model comes near the box: most edges have none around, and need no closer look
static qboolean EC_BoxTouched(const vec3_t mins, const vec3_t maxs) {
    int lo[3], hi[3], a, x, y, z, i;
    double cells = 1.0;

    if (!ect.numTris)
        return qfalse;
    for (a = 0; a < 3; a++) {
        lo[a] = (int)floor(mins[a] / EC_TGRID_CELL);
        hi[a] = (int)floor(maxs[a] / EC_TGRID_CELL);
        cells *= (double)(hi[a] - lo[a] + 1);
    }
    if (!(cells >= 1.0) || cells > 2048.0)
        return qtrue;  // too big to tell cheaply
    for (x = lo[0]; x <= hi[0]; x++)
        for (y = lo[1]; y <= hi[1]; y++)
            for (z = lo[2]; z <= hi[2]; z++) {
                for (i = ect.head[EC_TGridHash(x, y, z)]; i >= 0; i = ect.next[i]) {
                    const float* t = ect.tri[ect.ref[i]];
                    for (a = 0; a < 3; a++) {
                        if (MIN(MIN(t[a], t[3 + a]), t[6 + a]) > maxs[a] || MAX(MAX(t[a], t[3 + a]), t[6 + a]) < mins[a])
                            break;
                    }
                    if (a == 3)
                        return qtrue;
                }
            }
    return qfalse;
}

// a curve or a model touches the edge at p, or one of its faces as deep as a chip may cut
static qboolean EC_EdgeTouched(const ecEdge_t* e, const vec3_t p, const float* dmax) {
    int j;
    float d;
    vec3_t q;

    if (!ect.numTris)
        return qfalse;
    if (EC_Touched(p))
        return qtrue;
    for (j = 0; j < 2; j++) {
        for (d = 1.0f; d < dmax[j] + 1.0f; d += 1.0f) {
            VectorMA(p, MIN(d, dmax[j]), e->t[j], q);
            if (EC_Touched(q))
                return qtrue;
        }
    }
    return qfalse;
}

static void EC_FindEdgesPass(void) {
    int s, i, j;
    float maxDepth = 8.0f * ec.depthScale;

    for (s = 0; s < ec.numBSides; s++) {
        ecSide_t* side = &ec.bsides[s];
        int first = ec.brushFirstSide[side->brush];
        int numSides = ec.brushes[side->brush].numSides;

        if (!side->numPts || !side->numCand)
            continue;

        for (i = 0; i < side->numPts; i++) {
            const float* a = ec.pts[side->firstPt + i];
            const float* b = ec.pts[side->firstPt + (i + 1) % side->numPts];
            ecSide_t* other = NULL;
            ecEdge_t proto;
            float len, c, dmax[2];
            int o, numSamples, k, runStart;
            qboolean mayTouch, startTouched = qfalse;
            float u;

            // the other face of this edge
            for (o = 0; o < numSides; o++) {
                ecSide_t* os = &ec.bsides[first + o];
                if (first + o == s || !os->numPts)
                    continue;
                if (fabs(DotProduct(a, os->normal) - os->dist) < 0.05f && fabs(DotProduct(b, os->normal) - os->dist) < 0.05f) {
                    other = os;
                    break;
                }
            }
            if (!other || other - ec.bsides < s || !other->numCand)
                continue;

            Com_Memset(&proto, 0, sizeof(proto));
            VectorSubtract(b, a, proto.dir);
            len = VectorNormalize(proto.dir);
            if (len < EC_MIN_RUN)
                continue;

            c = DotProduct(side->normal, other->normal);
            // shallow bends (bevels, faceted cylinders: under ~53 degrees) or knife sharp
            if (c > 0.6f || c < -0.9f)
                continue;

            ec.numEdgesFound++;

            proto.side[0] = s;
            proto.side[1] = other - ec.bsides;
            VectorCopy(a, proto.org);
            VectorCopy(side->normal, proto.n[0]);
            VectorCopy(other->normal, proto.n[1]);
            VectorAdd(side->normal, other->normal, proto.bis);
            VectorNormalize(proto.bis);
            for (j = 0; j < 2; j++) {
                const float* nA = proto.n[j];
                const float* nB = proto.n[j ^ 1];
                VectorMA(nB, -DotProduct(nA, nB), nA, proto.t[j]);
                VectorScale(proto.t[j], -1.0f, proto.t[j]);
                VectorNormalize(proto.t[j]);
            }
            // thin trims keep most of their face
            dmax[0] = MIN(maxDepth, 0.2f * EC_SideWidth(side, proto.org, proto.t[0]));
            dmax[1] = MIN(maxDepth, 0.2f * EC_SideWidth(other, proto.org, proto.t[1]));
            if (dmax[0] < 1.0f || dmax[1] < 1.0f)
                continue;

            // the line of the edge, whatever brush it belongs to: its direction one way, its faces in one order
            {
                vec3_t foot;
                float along = DotProduct(proto.org, proto.dir);
                int ax;

                proto.uwSign = 1.0f;
                for (ax = 0; ax < 3; ax++) {
                    if (fabs(proto.dir[ax]) > 0.001f) {
                        proto.uwSign = (proto.dir[ax] < 0.0f) ? -1.0f : 1.0f;
                        break;
                    }
                }
                proto.uw0 = proto.uwSign * along;
                proto.flipS = 0;
                for (ax = 0; ax < 3; ax++) {
                    if (fabs(proto.n[0][ax] - proto.n[1][ax]) > 0.001f) {
                        proto.flipS = proto.n[0][ax] > proto.n[1][ax];
                        break;
                    }
                }
                VectorMA(proto.org, -along, proto.dir, foot);  // the line's point nearest the origin
                proto.seed = EC_Hash((unsigned)(int)floor(foot[0] * 2.0f + 0.5f) * 73856093U ^ (unsigned)(int)floor(foot[1] * 2.0f + 0.5f) * 19349663U ^
                                     (unsigned)(int)floor(foot[2] * 2.0f + 0.5f) * 83492791U ^
                                     EC_Hash((unsigned)(int)floor(proto.uwSign * proto.dir[0] * 64.0f + 0.5f) * 31U ^ (unsigned)(int)floor(proto.uwSign * proto.dir[1] * 64.0f + 0.5f) * 131U ^
                                             (unsigned)(int)floor(proto.uwSign * proto.dir[2] * 64.0f + 0.5f) * 1031U));
            }

            {
                vec3_t mins, maxs;
                float reach = MAX(dmax[0], dmax[1]) + 1.0f + EC_TOUCH_RADIUS;
                int ax;

                ClearBounds(mins, maxs);
                AddPointToBounds(a, mins, maxs);
                AddPointToBounds(b, mins, maxs);
                for (ax = 0; ax < 3; ax++) {
                    mins[ax] -= reach;
                    maxs[ax] += reach;
                }
                mayTouch = EC_BoxTouched(mins, maxs);
            }

            // open stretches
            numSamples = (int)floor((len - 1.0f) / EC_SAMPLE_STEP) + 1;
            runStart = -1;
            for (k = 0; k <= numSamples; k++) {
                qboolean open = qfalse;

                u = 0.5f + (float)k * EC_SAMPLE_STEP;
                if (k < numSamples && u <= len - 0.5f) {
                    vec3_t p, q;

                    VectorMA(proto.org, u, proto.dir, p);
                    open = qtrue;
                    VectorMA(p, 1.0f, proto.bis, q);
                    if (EC_PointInSolid(q))
                        open = qfalse;
                    for (j = 0; j < 2 && open; j++) {
                        VectorMA(p, 1.0f, proto.t[j], q);
                        if (!EC_Covered(&ec.bsides[proto.side[j]], q))
                            open = qfalse;
                        VectorMA(q, 0.5f, proto.n[j], q);
                        if (open && EC_PointInSolid(q))
                            open = qfalse;
                    }
                    if (open && mayTouch && EC_EdgeTouched(&proto, p, dmax)) {
                        open = qfalse;
                        ect.numHeld++;
                        if (k == 0)
                            startTouched = qtrue;
                    }
                }

                if (open) {
                    if (runStart < 0)
                        runStart = k;
                } else if (runStart >= 0) {
                    float ra = 0.5f + (float)runStart * EC_SAMPLE_STEP - 0.5f * EC_SAMPLE_STEP;
                    float rb = 0.5f + (float)(k - 1) * EC_SAMPLE_STEP + 0.5f * EC_SAMPLE_STEP;

                    ra = MAX(ra, 0.0f);
                    rb = MIN(rb, len);
                    /*
                    The first sample is half a unit in: the curves of a crease
                    that starts at the edge's corner are within reach of it,
                    and of no other.  The far end never minds (its last sample
                    is up to two units in, and a run that close to the corner
                    reaches it); without this a stretch would go on in a
                    curved rim only where its edge happens to run towards it.
                    */
                    if (runStart == 0 || (runStart == 1 && startTouched && !r_edgeChipVerify->integer && EC_RimStartsAt(&proto, a, 0)))
                        ra = 0.0f;
                    if (rb > len - EC_SAMPLE_STEP)
                        rb = len;
                    if (rb - ra >= EC_MIN_RUN) {
                        EC_GROW(ec_runs, ec_numRuns, ec_maxRuns, 1);
                        if (ec_runs) {
                            ecRun_t* run = &ec_runs[ec_numRuns++];
                            run->proto = proto;
                            run->ra = ra;
                            run->rb = rb;
                            run->dmax[0] = dmax[0];
                            run->dmax[1] = dmax[1];
                        } else {
                            ec_numRuns = ec_maxRuns = 0;
                        }
                        EC_AddRunOnce(&proto, ra, rb, dmax);
                        ec.numEdgesExposed++;
                        if (rb - ra >= 96.0f) {
                            vec3_t mid;
                            VectorMA(proto.org, 0.5f * (ra + rb), proto.dir, mid);
                            if (ri.Cvar_VariableIntegerValue("developer"))
                                ri.Printf(PRINT_ALL, "edgechip: %.0f long at (%.1f %.1f %.1f) dir (%.2f %.2f %.2f) out (%.2f %.2f %.2f)\n", rb - ra, mid[0], mid[1], mid[2],
                                      proto.dir[0], proto.dir[1], proto.dir[2], proto.bis[0], proto.bis[1], proto.bis[2]);
                        }
                    }
                    runStart = -1;
                }
            }
        }
    }
}

static int ec_numJoined, ec_numRimJoined;

// a stretch left plain no longer carries the cut past its joints: the neighbours close there, tapered as any end
static void EC_CloseJoints(void) {
    int a, b, k, s, which[2];
    qboolean swapped;
    vec3_t at;

    for (a = 0; a < ec.numEdges; a++) {
        const ecEdge_t* A = &ec.edges[a];

        if (!A->dropped || (!A->join[0] && !A->join[1]))
            continue;
        for (b = 0; b < ec.numEdges; b++) {
            ecEdge_t* B = &ec.edges[b];

            if (b == a || B->dropped || !EC_StretchesMeet(A, B, which, &swapped, at) || !B->join[which[1]])
                continue;
            for (k = 0; k < B->numSamples; k++) {
                int si = B->firstSample + k;
                float taper = EC_Smooth((which[1] ? B->ub - ec.su[si] : ec.su[si] - B->ua) / EC_TAPER);

                if ((which[1] && k == B->numSamples - 1) || (!which[1] && k == 0))
                    taper = 0.0f;
                for (s = 0; s < 2; s++)
                    ec.sd[s][si] *= taper;
                ec.sr[si] *= taper;
                ec.sr2[si] *= taper;
            }
            B->join[which[1]] = 0;
            ec_numJoined--;
        }
    }
}

static void EC_FindEdges(void) {
    int i;

    // where the stretches end is not known until they are all found
    ec_jointPass = qtrue;
    ec_numJoints = ec_numRuns = 0;
    EC_FindEdgesPass();
    // the sealing proof drops stretches after the cut: with it every stretch closes at both ends
    if (!r_edgeChipVerify->integer)
        EC_FindJoints();
    ec_jointPass = qfalse;

    // again, now with their profiles: the same stretches in the same order
    ec.numEdges = ec.numSamples = 0;
    ec.numEdgesOverlap = ec.numSamplesClamped = 0;
    for (i = 0; i < ec_numRuns; i++)
        EC_AddRunOnce(&ec_runs[i].proto, ec_runs[i].ra, ec_runs[i].rb, ec_runs[i].dmax);
    ec_numJoined = ec_numJoints ? EC_JoinRuns() : 0;
    ec_numRimJoined = EC_JoinRims();
    EC_FREE(ec_joints);
    EC_FREE(ec_runs);
    ec_numJoints = ec_maxJoints = ec_numRuns = ec_maxRuns = 0;
}

/*
=============================================================================
step 3: clipping the faces
=============================================================================
*/

static void EC_PolysAdd(ecPolys_t* pl, const ecVert_t* v, int n) {
    if (n < 3)
        return;
    EC_GROW(pl->v, pl->numV, pl->maxV, n);
    if (pl->numP + 1 > pl->maxP) {
        int newMax = pl->maxP ? pl->maxP * 2 : 256;
        int* nf = malloc(newMax * sizeof(int));
        int* nc = malloc(newMax * sizeof(int));
        if (pl->first) {
            Com_Memcpy(nf, pl->first, pl->numP * sizeof(int));
            Com_Memcpy(nc, pl->count, pl->numP * sizeof(int));
            free(pl->first);
            free(pl->count);
        }
        pl->first = nf;
        pl->count = nc;
        pl->maxP = newMax;
    }
    Com_Memcpy(pl->v + pl->numV, v, n * sizeof(*v));
    pl->first[pl->numP] = pl->numV;
    pl->count[pl->numP] = n;
    pl->numV += n;
    pl->numP++;
}

static void EC_PolysFree(ecPolys_t* pl) {
    EC_FREE(pl->v);
    EC_FREE(pl->first);
    EC_FREE(pl->count);
    Com_Memset(pl, 0, sizeof(*pl));
}

static qboolean EC_VertLess(const ecVert_t* a, const ecVert_t* b) {
    if (a->xyz[0] != b->xyz[0])
        return a->xyz[0] < b->xyz[0];
    if (a->xyz[1] != b->xyz[1])
        return a->xyz[1] < b->xyz[1];
    return a->xyz[2] < b->xyz[2];
}

static void EC_LerpVert(const ecVert_t* a, const ecVert_t* b, float t, ecVert_t* out) {
    int i;
    for (i = 0; i < 3; i++)
        out->xyz[i] = a->xyz[i] + t * (b->xyz[i] - a->xyz[i]);
    for (i = 0; i < 2; i++) {
        out->st[i] = a->st[i] + t * (b->st[i] - a->st[i]);
        out->lm[i] = a->lm[i] + t * (b->lm[i] - a->lm[i]);
    }
    for (i = 0; i < 4; i++)
        out->color[i] = a->color[i] + t * (b->color[i] - a->color[i]);
}

#define EC_ON_EPS 0.002f

/*
Splits a convex polygon by f(p) = dot(p, fn) - fd: front f >= 0, back f <= 0.
The point where an edge crosses is always worked out from the same end of the
edge, so the polygon on the other side of that edge gets the same bits.
*/
static void EC_Split(const ecPoly_t* in, const vec3_t fn, float fd, ecPoly_t* front, ecPoly_t* back) {
    float dists[EC_MAX_PPTS];
    int sides[EC_MAX_PPTS];
    int i, nf = 0, nb = 0;

    for (i = 0; i < in->n; i++) {
        dists[i] = DotProduct(in->v[i].xyz, fn) - fd;
        sides[i] = (dists[i] > EC_ON_EPS) ? 1 : (dists[i] < -EC_ON_EPS) ? -1 : 0;
        if (sides[i] > 0)
            nf++;
        else if (sides[i] < 0)
            nb++;
    }

    if (!nb) {
        if (front)
            *front = *in;
        if (back)
            back->n = 0;
        return;
    }
    if (!nf) {
        if (back)
            *back = *in;
        if (front)
            front->n = 0;
        return;
    }

    if (front)
        front->n = 0;
    if (back)
        back->n = 0;

    for (i = 0; i < in->n; i++) {
        int j = (i + 1) % in->n;
        ecVert_t mid;

        if (sides[i] >= 0 && front && front->n < EC_MAX_PPTS)
            front->v[front->n++] = in->v[i];
        if (sides[i] <= 0 && back && back->n < EC_MAX_PPTS)
            back->v[back->n++] = in->v[i];

        if (sides[i] == 0 || sides[j] == 0 || sides[i] == sides[j])
            continue;

        if (EC_VertLess(&in->v[i], &in->v[j]))
            EC_LerpVert(&in->v[i], &in->v[j], dists[i] / (dists[i] - dists[j]), &mid);
        else
            EC_LerpVert(&in->v[j], &in->v[i], dists[j] / (dists[j] - dists[i]), &mid);

        if (front && front->n < EC_MAX_PPTS)
            front->v[front->n++] = mid;
        if (back && back->n < EC_MAX_PPTS)
            back->v[back->n++] = mid;
    }
}

static void EC_AddSeg(int edge, int sideIdx, int surf, const ecVert_t* a, const ecVert_t* b) {
    const ecEdge_t* e = &ec.edges[edge];
    ecSeg_t* sg;
    vec3_t d;
    float ua, ub;

    VectorSubtract(a->xyz, e->org, d);
    ua = DotProduct(d, e->dir);
    VectorSubtract(b->xyz, e->org, d);
    ub = DotProduct(d, e->dir);
    if (ub - ua < 0.0005f)
        return;

    EC_GROW(ec.segs, ec.numSegs, ec.maxSegs, 1);
    sg = &ec.segs[ec.numSegs++];
    sg->edge = edge;
    sg->side = sideIdx;
    sg->surf = surf;
    sg->ua = ua;
    sg->ub = ub;
    VectorCopy(a->xyz, sg->pa);
    VectorCopy(b->xyz, sg->pb);
}

/*
The cut of one face by one edge: what is kept of a convex polygon is the part
above the cut line, v >= d(u), where d is the depth profile (0 outside the open
stretch).  Its outline is the polygon's own outline where that is above the
line, and the line itself in between.  Every new vertex is either where the
line crosses an edge of the polygon (worked out from the two ends of that
edge in a fixed order, so the polygon on the other side of the edge gets the
very same vertex) or a point of the line inside the polygon: no T junctions.
The outline is triangulated by ear clipping.
*/

typedef struct {
    ecVert_t v;
    float u, w;   // along the edge, away from it
    float f;      // w - d(u)
    int cls;      // 1 kept, 0 on the line, -1 cut away
} ecLoopPt_t;

#define EC_MAX_LOOP 2048

static ecLoopPt_t ec_bnd[EC_MAX_LOOP];
static ecLoopPt_t ec_loop[EC_MAX_LOOP];
static int ec_bndNext[EC_MAX_LOOP];
static byte ec_bndUsed[EC_MAX_LOOP];
static byte ec_bndOutCut[EC_MAX_LOOP];

typedef struct {
    const ecEdge_t* e;
    int edge, side, surf;
    const float* t;
    const float* su;
    const float* sd;
    float orgT, orgU;
    int n;  // samples - 1
} ecCut_t;

#define EC_F_EPS 0.002f

static float EC_CutU(const ecCut_t* c, const float* p) {
    return DotProduct(p, c->e->dir) - c->orgU;
}

static float EC_CutW(const ecCut_t* c, const float* p) {
    return DotProduct(p, c->t) - c->orgT;
}

// the piece of the line over u: -1 outside the open stretch (d = 0 there)
static int EC_CutPiece(const ecCut_t* c, float u) {
    int k;

    // at a joint the cut is as deep at the stretch's very end: a polygon split there has its side on it
    if (c->e->join[0] ? u < c->su[0] - 0.002f : u <= c->su[0])
        return -1;
    if (c->e->join[1] ? u > c->su[c->n] + 0.002f : u >= c->su[c->n])
        return -1;
    k = (int)((u - c->su[0]) / (c->su[c->n] - c->su[0]) * (float)c->n);
    k = MAX(0, MIN(c->n - 1, k));
    while (k > 0 && u < c->su[k])
        k--;
    while (k < c->n - 1 && u > c->su[k + 1])
        k++;
    return k;
}

// f(p) = dot(p, fn) - fd is w - d(u) on piece k
static void EC_CutPlane(const ecCut_t* c, int k, vec3_t fn, float* fd) {
    if (k < 0) {
        VectorCopy(c->t, fn);
        *fd = c->orgT;
    } else {
        float slope = (c->sd[k + 1] - c->sd[k]) / MAX(c->su[k + 1] - c->su[k], 0.0001f);
        VectorMA(c->t, -slope, c->e->dir, fn);
        *fd = c->orgT + c->sd[k] - slope * (c->orgU + c->su[k]);
    }
}

static float EC_CutF(const ecCut_t* c, const float* p) {
    vec3_t fn;
    float fd;

    EC_CutPlane(c, EC_CutPiece(c, EC_CutU(c, p)), fn, &fd);
    return DotProduct(p, fn) - fd;
}

static void EC_LoopPtSet(const ecCut_t* c, ecLoopPt_t* lp, const ecVert_t* v) {
    lp->v = *v;
    lp->u = EC_CutU(c, v->xyz);
    lp->w = EC_CutW(c, v->xyz);
    lp->f = EC_CutF(c, v->xyz);
    lp->cls = (lp->f > EC_F_EPS) ? 1 : (lp->f < -EC_F_EPS) ? -1 : 0;
}

/*
Where the line crosses the edge a -> b, in order from a to b.  The work is
done from the lesser end, so both polygons sharing the edge agree.
*/
static int EC_EdgeCrossings(const ecCut_t* c, const ecVert_t* a, const ecVert_t* b, ecLoopPt_t* out, int maxOut) {
    const ecVert_t *c0 = a, *c1 = b;
    qboolean reversed = qfalse;
    float u0, u1, s[EC_MAX_LOOP / 4 + 2];
    int ns = 0, i, k, num = 0;
    float fs[EC_MAX_LOOP / 4 + 2];
    vec3_t fn;
    float fd;

    if (EC_VertLess(b, a)) {
        c0 = b;
        c1 = a;
        reversed = qtrue;
    }

    u0 = EC_CutU(c, c0->xyz);
    u1 = EC_CutU(c, c1->xyz);

    // the line's corners along the edge
    s[ns++] = 0.0f;
    if (fabs(u1 - u0) > 0.0001f) {
        float lo = MIN(u0, u1), hi = MAX(u0, u1);
        for (k = 0; k <= c->n && ns < (int)ARRAY_LEN(s) - 1; k++) {
            int kk = (u1 > u0) ? k : c->n - k;
            if (c->su[kk] > lo + 0.0001f && c->su[kk] < hi - 0.0001f)
                s[ns++] = (c->su[kk] - u0) / (u1 - u0);
        }
    }
    s[ns++] = 1.0f;

    // f at each corner, on the piece on the far side of it
    for (i = 0; i < ns; i++) {
        int seg = (i + 1 < ns) ? i : i - 1;
        float sm = 0.5f * (s[seg] + s[seg + 1]);
        int piece = EC_CutPiece(c, u0 + sm * (u1 - u0));
        float f0, f1;

        EC_CutPlane(c, piece, fn, &fd);
        f0 = DotProduct(c0->xyz, fn) - fd;
        f1 = DotProduct(c1->xyz, fn) - fd;
        fs[i] = f0 + s[i] * (f1 - f0);
    }

    for (i = 0; i + 1 < ns && num < maxOut; i++) {
        qboolean ka = fs[i] >= -EC_F_EPS, kb = fs[i + 1] >= -EC_F_EPS;
        float sc;

        if (ka == kb)
            continue;

        if (ka && fabs(fs[i]) <= EC_F_EPS) {
            // the line leaves the edge at one of its corners
            if (i == 0)
                continue;  // at the end of the edge: that vertex is the point
            sc = s[i];
        } else if (kb && fabs(fs[i + 1]) <= EC_F_EPS) {
            if (i + 1 == ns - 1)
                continue;
            sc = s[i + 1];
        } else {
            float sm = 0.5f * (s[i] + s[i + 1]), f0, f1;
            int piece = EC_CutPiece(c, u0 + sm * (u1 - u0));

            EC_CutPlane(c, piece, fn, &fd);
            f0 = DotProduct(c0->xyz, fn) - fd;
            f1 = DotProduct(c1->xyz, fn) - fd;
            if (fabs(f0 - f1) < 1e-9f)
                continue;
            sc = Com_Clamp(s[i], s[i + 1], f0 / (f0 - f1));
        }

        EC_LerpVert(c0, c1, sc, &out[num].v);
        EC_LoopPtSet(c, &out[num], &out[num].v);
        out[num].cls = 0;
        out[num].f = 0.0f;
        num++;
    }

    if (reversed) {
        for (i = 0; i < num / 2; i++) {
            ecLoopPt_t tmp = out[i];
            out[i] = out[num - 1 - i];
            out[num - 1 - i] = tmp;
        }
    }
    return num;
}

static float EC_Cross2(const ecLoopPt_t* a, const ecLoopPt_t* b, const ecLoopPt_t* c) {
    return (b->u - a->u) * (c->w - a->w) - (b->w - a->w) * (c->u - a->u);
}

static qboolean EC_InTri2(const ecLoopPt_t* p, const ecLoopPt_t* a, const ecLoopPt_t* b, const ecLoopPt_t* c) {
    const float eps = 1e-6f;
    if ((p->u == a->u && p->w == a->w) || (p->u == b->u && p->w == b->w) || (p->u == c->u && p->w == c->w))
        return qfalse;
    return EC_Cross2(a, b, p) >= -eps && EC_Cross2(b, c, p) >= -eps && EC_Cross2(c, a, p) >= -eps;
}

static void EC_EmitTri(ecPolys_t* out, const ecVert_t* a, const ecVert_t* b, const ecVert_t* c) {
    ecVert_t v[3];
    v[0] = *a;
    v[1] = *b;
    v[2] = *c;
    EC_PolysAdd(out, v, 3);
}

// ear clipping of a simple polygon given counter clockwise in (u, w)
static void EC_EarClip(ecLoopPt_t* pts, int n, ecPolys_t* out, qboolean flip) {
    int idx[EC_MAX_LOOP];
    int i, guard = 0;
    float relax = 1e-7f;

    for (i = 0; i < n; i++)
        idx[i] = i;

    while (n > 3 && guard < 4 * EC_MAX_LOOP) {
        qboolean clipped = qfalse;

        for (i = 0; i < n; i++) {
            int ip = idx[(i + n - 1) % n], ic = idx[i], in = idx[(i + 1) % n];
            int j;
            float cr = EC_Cross2(&pts[ip], &pts[ic], &pts[in]);

            if (cr <= relax)
                continue;
            for (j = 0; j < n; j++) {
                int ij = idx[j];
                if (ij == ip || ij == ic || ij == in)
                    continue;
                if (EC_InTri2(&pts[ij], &pts[ip], &pts[ic], &pts[in]))
                    break;
            }
            if (j < n)
                continue;

            if (flip)
                EC_EmitTri(out, &pts[ip].v, &pts[in].v, &pts[ic].v);
            else
                EC_EmitTri(out, &pts[ip].v, &pts[ic].v, &pts[in].v);
            memmove(&idx[i], &idx[i + 1], (n - i - 1) * sizeof(int));
            n--;
            clipped = qtrue;
            break;
        }

        if (!clipped) {
            // only flat corners left: drop one; if that fails too, a fan
            if (relax > 0.0f) {
                relax = -1e-6f;
                continue;
            }
            break;
        }
        guard++;
    }

    if (n >= 3) {
        for (i = 1; i + 1 < n; i++) {
            if (EC_Cross2(&pts[idx[0]], &pts[idx[i]], &pts[idx[i + 1]]) <= 0.0f)
                continue;
            if (flip)
                EC_EmitTri(out, &pts[idx[0]].v, &pts[idx[i + 1]].v, &pts[idx[i]].v);
            else
                EC_EmitTri(out, &pts[idx[0]].v, &pts[idx[i]].v, &pts[idx[i + 1]].v);
        }
    }
}

// attributes of a point inside a convex polygon (affine over it)
static void EC_PolyAttribs(const ecCut_t* c, const ecPoly_t* q, const vec3_t p, ecVert_t* out) {
    int i, j, a = 0, b = 1, k = 2;
    float best = -1.0f, bary[3];
    float pu = EC_CutU(c, p), pw = EC_CutW(c, p);
    float qu[EC_MAX_PPTS], qw[EC_MAX_PPTS];

    for (i = 0; i < q->n; i++) {
        qu[i] = EC_CutU(c, q->v[i].xyz);
        qw[i] = EC_CutW(c, q->v[i].xyz);
    }
    for (i = 1; i < q->n; i++) {
        for (j = i + 1; j < q->n; j++) {
            float ar = fabs((qu[i] - qu[0]) * (qw[j] - qw[0]) - (qw[i] - qw[0]) * (qu[j] - qu[0]));
            if (ar > best) {
                best = ar;
                b = i;
                k = j;
            }
        }
    }

    {
        float d = (qu[b] - qu[a]) * (qw[k] - qw[a]) - (qu[k] - qu[a]) * (qw[b] - qw[a]);
        if (fabs(d) < 1e-9f) {
            *out = q->v[0];
            VectorCopy(p, out->xyz);
            return;
        }
        bary[1] = ((pu - qu[a]) * (qw[k] - qw[a]) - (qu[k] - qu[a]) * (pw - qw[a])) / d;
        bary[2] = ((qu[b] - qu[a]) * (pw - qw[a]) - (pu - qu[a]) * (qw[b] - qw[a])) / d;
        bary[0] = 1.0f - bary[1] - bary[2];
    }

    Com_Memset(out, 0, sizeof(*out));
    VectorCopy(p, out->xyz);
    for (i = 0; i < 2; i++) {
        out->st[i] = bary[0] * q->v[a].st[i] + bary[1] * q->v[b].st[i] + bary[2] * q->v[k].st[i];
        out->lm[i] = bary[0] * q->v[a].lm[i] + bary[1] * q->v[b].lm[i] + bary[2] * q->v[k].lm[i];
    }
    for (i = 0; i < 4; i++)
        out->color[i] = bary[0] * q->v[a].color[i] + bary[1] * q->v[b].color[i] + bary[2] * q->v[k].color[i];
}

static void EC_CutPoly(const ecCut_t* c, const ecPoly_t* qin, ecPolys_t* out) {
    ecPoly_t q = *qin;
    float area = 0.0f;
    int i, nb = 0, numKept = 0, numCut = 0;
    qboolean flip = qfalse;

    if (q.n < 3)
        return;

    // counter clockwise in (u, w)
    for (i = 0; i < q.n; i++) {
        const float* p0 = q.v[i].xyz;
        const float* p1 = q.v[(i + 1) % q.n].xyz;
        area += EC_CutU(c, p0) * EC_CutW(c, p1) - EC_CutU(c, p1) * EC_CutW(c, p0);
    }
    if (area < 0.0f) {
        for (i = 0; i < q.n / 2; i++) {
            ecVert_t tmp = q.v[i];
            q.v[i] = q.v[q.n - 1 - i];
            q.v[q.n - 1 - i] = tmp;
        }
        flip = qtrue;  // put back the original facing when emitting
    }

    // outline with the crossings
    for (i = 0; i < q.n && nb < EC_MAX_LOOP - 64; i++) {
        int num;

        EC_LoopPtSet(c, &ec_bnd[nb], &q.v[i]);
        nb++;
        num = EC_EdgeCrossings(c, &q.v[i], &q.v[(i + 1) % q.n], &ec_bnd[nb], 60);
        nb += num;
    }

    // which pieces of the outline are cut away
    for (i = 0; i < nb; i++) {
        vec3_t mid;
        ec_bndNext[i] = (i + 1) % nb;
        ec_bndUsed[i] = 0;
        VectorAdd(ec_bnd[i].v.xyz, ec_bnd[ec_bndNext[i]].v.xyz, mid);
        VectorScale(mid, 0.5f, mid);
        ec_bndOutCut[i] = EC_CutF(c, mid) < -EC_F_EPS;
    }
    for (i = 0; i < nb; i++) {
        if (ec_bndOutCut[i])
            numCut++;
        else
            numKept++;
    }
    if (!numCut) {
        EC_PolysAdd(out, qin->v, qin->n);
        return;
    }
    if (!numKept)
        return;

    for (;;) {
        int start = -1, cur, nl = 0, steps = 0;

        for (i = 0; i < nb; i++) {
            if (!ec_bndUsed[i] && !ec_bndOutCut[i] && ec_bnd[i].cls >= 0) {
                start = i;
                break;
            }
        }
        if (start < 0)
            break;

        cur = start;
        while (steps++ < 4 * EC_MAX_LOOP && nl < EC_MAX_LOOP - 2) {
            if (ec_bndUsed[cur])
                break;
            ec_bndUsed[cur] = 1;
            ec_loop[nl++] = ec_bnd[cur];

            if (ec_bndOutCut[cur]) {
                // down into the cut: follow the line to where the outline comes back out
                int j, exit = -1, k;
                float bestU = 1e30f;
                const ecLoopPt_t* from = &ec_bnd[cur];
                ecVert_t prev = from->v;

                for (j = 0; j < nb; j++) {
                    int pj = (j + nb - 1) % nb;
                    if (j == cur || ec_bndOutCut[j] || !ec_bndOutCut[pj])
                        continue;
                    if (ec_bnd[j].u > from->u + 0.0001f && ec_bnd[j].u < bestU) {
                        bestU = ec_bnd[j].u;
                        exit = j;
                    }
                }
                // a cut off tip (sliver polygons): the line comes back out of the
                // outline at about the same u, where the cut run along the outline ends
                {
                    int nj = ec_bndNext[cur];
                    for (k = 0; k < nb && ec_bndOutCut[nj]; k++)
                        nj = ec_bndNext[nj];
                    if (nj != cur && !ec_bndOutCut[nj] && fabs(ec_bnd[nj].u - from->u) <= 0.001f && (exit < 0 || ec_bnd[nj].u <= bestU)) {
                        exit = nj;
                        bestU = MAX(ec_bnd[nj].u, from->u);
                    }
                }
                if (exit < 0)
                    break;

                for (k = 1; k < c->n && nl < EC_MAX_LOOP - 2; k++) {
                    vec3_t p;
                    ecVert_t gv;

                    if (c->su[k] <= from->u + 0.0001f || c->su[k] >= bestU - 0.0001f)
                        continue;
                    VectorMA(c->e->org, c->su[k], c->e->dir, p);
                    VectorMA(p, c->sd[k], c->t, p);
                    EC_PolyAttribs(c, &q, p, &gv);
                    EC_LoopPtSet(c, &ec_loop[nl], &gv);
                    ec_loop[nl].cls = 0;
                    EC_AddSeg(c->edge, c->side, c->surf, &prev, &gv);
                    prev = gv;
                    nl++;
                }
                EC_AddSeg(c->edge, c->side, c->surf, &prev, &ec_bnd[exit].v);
                cur = exit;
                continue;
            }

            cur = ec_bndNext[cur];
        }

        if (nl >= 3)
            EC_EarClip(ec_loop, nl, out, flip);
    }
}

/*
The cut of a polygon is checked by its area: what was kept and what the
profile takes away must add up to the polygon.  A polygon the cut gets wrong
(slivers, nearly flat corners) is left whole, which can never open a hole.
*/

#define EC_AREA_PTS (EC_MAX_PPTS + 8)

// keeps the part of a (u, w) polygon where a * u + b * w + c <= 0
static int EC_Clip2D(const double* in, int n, double a, double b, double c, double* out) {
    int i, m = 0;

    for (i = 0; i < n && m < EC_AREA_PTS - 1; i++) {
        const double* p = in + 2 * i;
        const double* q = in + 2 * ((i + 1) % n);
        double dp = a * p[0] + b * p[1] + c, dq = a * q[0] + b * q[1] + c;

        if (dp <= 0.0) {
            out[2 * m] = p[0];
            out[2 * m + 1] = p[1];
            m++;
        }
        if ((dp < 0.0 && dq > 0.0) || (dp > 0.0 && dq < 0.0)) {
            double t = dp / (dp - dq);
            out[2 * m] = p[0] + t * (q[0] - p[0]);
            out[2 * m + 1] = p[1] + t * (q[1] - p[1]);
            m++;
        }
    }
    return m;
}

static double EC_Area2D(const double* p, int n) {
    double a = 0.0;
    int i;

    for (i = 0; i < n; i++) {
        const double* q = p + 2 * ((i + 1) % n);
        a += p[2 * i] * q[1] - q[0] * p[2 * i + 1];
    }
    return 0.5 * fabs(a);
}

static void EC_PolyUW(const ecCut_t* c, const ecVert_t* v, int n, double* uw) {
    int i;

    for (i = 0; i < n; i++) {
        uw[2 * i] = (double)DotProduct(v[i].xyz, c->e->dir) - (double)c->orgU;
        uw[2 * i + 1] = (double)DotProduct(v[i].xyz, c->t) - (double)c->orgT;
    }
}

// area of a polygon under the cut line (w < d(u))
static double EC_CutAwayArea(const ecCut_t* c, const double* uw, int n) {
    double a = 0.0, umin = 1e30, umax = -1e30;
    double t0[2 * EC_AREA_PTS], t1[2 * EC_AREA_PTS], t2[2 * EC_AREA_PTS];
    int i, k;

    for (i = 0; i < n; i++) {
        umin = MIN(umin, uw[2 * i]);
        umax = MAX(umax, uw[2 * i]);
    }
    for (k = 0; k < c->n; k++) {
        double u0 = c->su[k], u1 = c->su[k + 1], slope;
        int m;

        if (u1 <= umin || u0 >= umax || u1 - u0 < 1e-6)
            continue;
        slope = (c->sd[k + 1] - c->sd[k]) / (u1 - u0);
        m = EC_Clip2D(uw, n, -1.0, 0.0, u0, t0);                           // u >= u0
        m = EC_Clip2D(t0, m, 1.0, 0.0, -u1, t1);                           // u <= u1
        m = EC_Clip2D(t1, m, -slope, 1.0, -(c->sd[k] - slope * u0), t2);  // w <= d(u)
        if (m >= 3)
            a += EC_Area2D(t2, m);
    }
    return a;
}

// cuts the band of one edge out of a polygon list
static void EC_ClipBand(const ecPolys_t* in, ecPolys_t* out, int edge, int sideIdx, int surf) {
    ecCut_t c;
    int p;

    c.e = &ec.edges[edge];
    c.edge = edge;
    c.side = sideIdx;
    c.surf = surf;
    c.t = c.e->t[sideIdx];
    c.su = ec.su + c.e->firstSample;
    c.sd = ec.sd[sideIdx] + c.e->firstSample;
    c.orgT = DotProduct(c.e->org, c.t);
    c.orgU = DotProduct(c.e->org, c.e->dir);
    c.n = c.e->numSamples - 1;

    for (p = 0; p < in->numP; p++) {
        ecPoly_t poly, front, back;
        float umin = 1e30f, umax = -1e30f, wmin = 1e30f;
        int i;

        poly.n = MIN(in->count[p], EC_MAX_PPTS);
        Com_Memcpy(poly.v, in->v + in->first[p], poly.n * sizeof(ecVert_t));

        for (i = 0; i < poly.n; i++) {
            float u = EC_CutU(&c, poly.v[i].xyz);
            float w = EC_CutW(&c, poly.v[i].xyz);
            umin = MIN(umin, u);
            umax = MAX(umax, u);
            wmin = MIN(wmin, w);
        }

        if (wmin >= c.e->vmax[sideIdx] || umax <= c.e->ua || umin >= c.e->ub) {
            EC_PolysAdd(out, poly.v, poly.n);
            continue;
        }

        // beyond the edge line: another face of this plane, never cut
        if (wmin < -EC_F_EPS) {
            EC_Split(&poly, c.t, c.orgT, &front, &back);
            EC_PolysAdd(out, back.v, back.n);
            poly = front;
            if (poly.n < 3)
                continue;
        }

        /*
        At a joint the cut does not come back up to the edge: it goes on, as
        deep, in the next stretch.  What the polygon has past the joint is the
        other stretch's to cut.
        */
        if (c.e->join[0] && umin < c.e->ua - 0.002f) {
            EC_Split(&poly, c.e->dir, c.orgU + c.e->ua, &front, &back);
            EC_PolysAdd(out, back.v, back.n);
            poly = front;
            if (poly.n < 3)
                continue;
        }
        if (c.e->join[1] && umax > c.e->ub + 0.002f) {
            EC_Split(&poly, c.e->dir, c.orgU + c.e->ub, &front, &back);
            EC_PolysAdd(out, front.v, front.n);
            poly = back;
            if (poly.n < 3)
                continue;
        }

        {
            int firstOut = out->numP, firstV = out->numV, firstSeg = ec.numSegs, o;
            double uw[2 * EC_AREA_PTS], areaIn, areaCut, areaOut = 0.0, perim = 0.0;

            EC_CutPoly(&c, &poly, out);

            EC_PolyUW(&c, poly.v, poly.n, uw);
            areaIn = EC_Area2D(uw, poly.n);
            areaCut = EC_CutAwayArea(&c, uw, poly.n);
            for (i = 0; i < poly.n; i++)
                perim += sqrt((uw[2 * i] - uw[2 * ((i + 1) % poly.n)]) * (uw[2 * i] - uw[2 * ((i + 1) % poly.n)]) +
                              (uw[2 * i + 1] - uw[2 * ((i + 1) % poly.n) + 1]) * (uw[2 * i + 1] - uw[2 * ((i + 1) % poly.n) + 1]));
            for (o = firstOut; o < out->numP; o++) {
                double ouw[2 * EC_AREA_PTS];
                int on = MIN(out->count[o], EC_MAX_PPTS);
                EC_PolyUW(&c, out->v + out->first[o], on, ouw);
                areaOut += EC_Area2D(ouw, on);
            }
            if (fabs(areaIn - areaCut - areaOut) > 0.002 + 0.0005 * perim) {
                if (r_edgeChipDebug->integer & 1)
                    ri.Printf(PRINT_ALL, "edgechip: cut of a polygon of surface %d by edge %d failed (area %.3f, cut %.3f, kept %.3f), left whole\n", surf, edge,
                              areaIn, areaCut, areaOut);
                out->numP = firstOut;
                out->numV = firstV;
                ec.numSegs = firstSeg;
                EC_PolysAdd(out, poly.v, poly.n);
                ec.numCutFailed++;
                continue;
            }
        }
    }
}

/*
=============================================================================
building the new surfaces
=============================================================================
*/

static void EC_UnpackVert(const srfVert_t* sv, ecVert_t* v) {
    int i;
    VectorCopy(sv->xyz, v->xyz);
    for (i = 0; i < 2; i++) {
        v->st[i] = sv->st[i];
        v->lm[i] = sv->lightmap[i];
    }
    for (i = 0; i < 4; i++)
        v->color[i] = sv->color[i] / 65535.0f;
}


static unsigned EC_VertHash(const srfVert_t* sv) {
    const unsigned* xyz = (const unsigned*)sv->xyz;
    const unsigned* st = (const unsigned*)sv->st;
    unsigned h = EC_Hash(xyz[0] ^ EC_Hash(xyz[1] ^ EC_Hash(xyz[2])));

    h ^= EC_Hash(st[0] + 31U * st[1]);
    h ^= (unsigned)(sv->normal[0] * 7 + sv->normal[1] * 13 + sv->normal[2] * 17);
    return h;
}

static void EC_BuildRehash(ecBuild_t* b, int newSize) {
    int i;

    EC_FREE(b->hash);
    b->hash = malloc(newSize * sizeof(int));
    b->hashSize = newSize;
    for (i = 0; i < newSize; i++)
        b->hash[i] = -1;
    for (i = 0; i < b->numVerts; i++) {
        unsigned h = EC_VertHash(&b->verts[i]) & (newSize - 1);
        b->next[i] = b->hash[h];
        b->hash[h] = i;
    }
}

// adds a vertex to a surface being built, welding identical ones
static int EC_BuildVert(ecBuild_t* b, const ecVert_t* v, const vec3_t normal, float shade) {
    srfVert_t sv;
    vec4_t color;
    vec3_t n;
    unsigned h;
    int i;

    Com_Memset(&sv, 0, sizeof(sv));
    VectorCopy(v->xyz, sv.xyz);
    sv.st[0] = v->st[0];
    sv.st[1] = v->st[1];
    sv.lightmap[0] = v->lm[0];
    sv.lightmap[1] = v->lm[1];
    VectorCopy(normal, n);
    R_VaoPackNormal(sv.normal, n);
    for (i = 0; i < 4; i++)
        color[i] = Com_Clamp(0.0f, 1.0f, v->color[i]);
    R_VaoPackColor(sv.color, color);

    if (!b->hash)
        EC_BuildRehash(b, 1024);

    h = EC_VertHash(&sv) & (b->hashSize - 1);
    for (i = b->hash[h]; i >= 0; i = b->next[i]) {
        const srfVert_t* o = &b->verts[i];
        if (o->xyz[0] == sv.xyz[0] && o->xyz[1] == sv.xyz[1] && o->xyz[2] == sv.xyz[2] && o->st[0] == sv.st[0] && o->st[1] == sv.st[1] &&
            o->lightmap[0] == sv.lightmap[0] && o->lightmap[1] == sv.lightmap[1] && o->normal[0] == sv.normal[0] &&
            o->normal[1] == sv.normal[1] && o->normal[2] == sv.normal[2] && b->shade[i] == shade)
            return i;
    }

    if (b->numVerts + 1 > b->maxVerts) {
        int newMax = b->maxVerts ? b->maxVerts * 2 : 256;
        srfVert_t* nv = malloc(newMax * sizeof(*nv));
        float* ns = malloc(newMax * sizeof(*ns));
        int* nn = malloc(newMax * sizeof(*nn));

        if (b->verts) {
            Com_Memcpy(nv, b->verts, b->numVerts * sizeof(*nv));
            Com_Memcpy(ns, b->shade, b->numVerts * sizeof(*ns));
            Com_Memcpy(nn, b->next, b->numVerts * sizeof(*nn));
            free(b->verts);
            free(b->shade);
            free(b->next);
        }
        b->verts = nv;
        b->shade = ns;
        b->next = nn;
        b->maxVerts = newMax;
    }

    b->verts[b->numVerts] = sv;
    b->shade[b->numVerts] = shade;
    b->next[b->numVerts] = b->hash[h];
    b->hash[h] = b->numVerts;
    b->numVerts++;

    if (b->numVerts > b->hashSize * 2)
        EC_BuildRehash(b, b->hashSize * 4);

    return b->numVerts - 1;
}

// is p inside a solid brush (tol: how far out of its planes still counts); *hides: one of them can hide geometry
// (gather: find the brushes near p first; otherwise the ones EC_BrushesInBox found last)
static qboolean EC_InBrushes(const vec3_t p, float tol, qboolean gather, qboolean* hides) {
    vec3_t mins, maxs;
    int k, j, in = 0;

    *hides = qfalse;
    if (gather) {
        VectorSet(mins, p[0] - 0.5f, p[1] - 0.5f, p[2] - 0.5f);
        VectorSet(maxs, p[0] + 0.5f, p[1] + 0.5f, p[2] + 0.5f);
        EC_BrushesInBox(mins, maxs);
    }
    for (k = 0; k < ecf.numBrushes; k++) {
        int b = ecf.brush[k];
        const dbrush_t* brush = &ec.brushes[b];
        for (j = 0; j < brush->numSides; j++) {
            const cplane_t* pl = &ec.w->planes[ec.sides[brush->firstSide + j].planeNum];
            if (DotProduct(p, pl->normal) - pl->dist > tol)
                break;
        }
        if (j < brush->numSides)
            continue;
        in = 1;
        if (EC_HullOk(b)) {
            *hides = qtrue;
            break;
        }
    }
    return in;
}


/*
A safety net triangle (sunk face, V, hull) stands only where a brush that
can hide it holds it: its corners and centre each inside one (a tenth of a
unit of slack).  Elsewhere it would stand in the open (a V under an edge of
a brush thinner than the V, a sunk face past its brush) or cover the sky.
Needs the brush grid (EC_BuildBrushGrid); without it every net is kept.
*/
static int ec_netTrisCut;

static qboolean EC_NetPointsHidden(const float* p0, const float* p1, const float* p2) {
    const float* p[3] = {p0, p1, p2};
    vec3_t mins, maxs, c;
    qboolean hides;
    int k;

    if (!ecb.stamp || (r_edgeChipDebug->integer & 32))
        return qtrue;
    ClearBounds(mins, maxs);
    VectorClear(c);
    for (k = 0; k < 3; k++) {
        AddPointToBounds(p[k], mins, maxs);
        VectorMA(c, 1.0f / 3.0f, p[k], c);
    }
    for (k = 0; k < 3; k++) {
        mins[k] -= 0.5f;
        maxs[k] += 0.5f;
    }
    ecf.failed = qfalse;
    EC_BrushesInBox(mins, maxs);
    if (ecf.failed)
        return qtrue;
    for (k = 0; k < 4; k++) {
        if (!EC_InBrushes(k < 3 ? p[k] : c, 0.1f, qfalse, &hides) || !hides)
            return qfalse;
    }
    return qtrue;
}

static qboolean EC_NetTriHidden(const ecBuild_t* b, int i0, int i1, int i2) {
    if (EC_NetPointsHidden(b->verts[i0].xyz, b->verts[i1].xyz, b->verts[i2].xyz))
        return qtrue;
    ec_netTrisCut++;
    return qfalse;
}

static int ec_safety;  // 0: chipped geometry, 1: sunk faces, 2: V under the stretches

static void EC_BuildTri(ecBuild_t* b, int i0, int i1, int i2) {
    if (i0 == i1 || i1 == i2 || i0 == i2)
        return;
    if (ec_safety) {
        int k = ec_safety - 1;
        if (!EC_NetTriHidden(b, i0, i1, i2))
            return;
        EC_GROW(b->safe[k], b->numSafe[k], b->maxSafe[k], 3);
        b->safe[k][b->numSafe[k]++] = i0;
        b->safe[k][b->numSafe[k]++] = i1;
        b->safe[k][b->numSafe[k]++] = i2;
        return;
    }
    EC_GROW(b->indexes, b->numIndexes, b->maxIndexes, 3);
    b->indexes[b->numIndexes++] = i0;
    b->indexes[b->numIndexes++] = i1;
    b->indexes[b->numIndexes++] = i2;
}

static void EC_BuildFree(ecBuild_t* b) {
    EC_FREE(b->verts);
    EC_FREE(b->shade);
    EC_FREE(b->next);
    EC_FREE(b->indexes);
    EC_FREE(b->hash);
    EC_FREE(b->safe[0]);
    EC_FREE(b->safe[1]);
    EC_FREE(b->lid);
    Com_Memset(b, 0, sizeof(*b));
}

static float EC_TriArea2(const float* a, const float* b, const float* c) {
    vec3_t e1, e2, n;
    VectorSubtract(b, a, e1);
    VectorSubtract(c, a, e2);
    CrossProduct(e1, e2, n);
    return DotProduct(n, n);
}

static void EC_SampleTri(int surfNum, int tri, const float* bary, const vec3_t p, ecVert_t* out);

// attributes of a point next to a surface, extrapolated from its original triangles
static void EC_SampleSurface(int surfNum, const vec3_t p, ecVert_t* out) {
    const msurface_t* surf = &ec.w->surfaces[surfNum];
    const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
    const float* n = cv->cullPlane.normal;
    vec3_t q;
    float best = -1e30f, bestBary[3] = {1.0f, 0.0f, 0.0f};
    int i, a0, a1, bestTri = 0;

    VectorMA(p, -(DotProduct(p, n) - cv->cullPlane.dist), n, q);
    EC_PlaneAxes(n, &a0, &a1);

    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        float bary[3], m;
        if (!EC_Bary(cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz, q, a0, a1, bary))
            continue;
        m = MIN(bary[0], MIN(bary[1], bary[2]));
        if (m > best) {
            best = m;
            bestTri = i;
            VectorCopy(bary, bestBary);
            if (m >= 0.0f)
                break;
        }
    }

    EC_SampleTri(surfNum, bestTri, bestBary, p, out);
}

// the largest triangle of a surface (its index in cv->indexes): one affine mapping for a whole net or hull side
static int ec_bigTriSurf = -1, ec_bigTri;

static int EC_SurfaceBigTri(int surfNum) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surfNum].data;
    float best = -1.0f;
    int i;

    if (ec_bigTriSurf == surfNum)
        return ec_bigTri;
    ec_bigTri = 0;
    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        float a = EC_TriArea2(cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz);
        if (a > best) {
            best = a;
            ec_bigTri = i;
        }
    }
    ec_bigTriSurf = surfNum;
    return ec_bigTri;
}

// attributes of a point next to a surface, extrapolated from one of its triangles
static void EC_SampleSurfaceOn(int surfNum, int tri, const vec3_t p, ecVert_t* out) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surfNum].data;
    const float* n = cv->cullPlane.normal;
    float bary[3] = {1.0f, 0.0f, 0.0f};
    vec3_t q;
    int a0, a1;

    VectorMA(p, -(DotProduct(p, n) - cv->cullPlane.dist), n, q);
    EC_PlaneAxes(n, &a0, &a1);
    if (!EC_Bary(cv->verts[cv->indexes[tri]].xyz, cv->verts[cv->indexes[tri + 1]].xyz, cv->verts[cv->indexes[tri + 2]].xyz, q, a0, a1, bary)) {
        bary[0] = 1.0f;
        bary[1] = bary[2] = 0.0f;
    }
    EC_SampleTri(surfNum, tri, bary, p, out);
}

static void EC_SampleTri(int surfNum, int tri, const float* bary, const vec3_t p, ecVert_t* out) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surfNum].data;
    int bestTri = tri;
    const float* bestBary = bary;
    {
        ecVert_t v[3];
        int k;

        for (k = 0; k < 3; k++)
            EC_UnpackVert(&cv->verts[cv->indexes[bestTri + k]], &v[k]);
        Com_Memset(out, 0, sizeof(*out));
        VectorCopy(p, out->xyz);
        for (k = 0; k < 3; k++) {
            int j;
            for (j = 0; j < 2; j++) {
                out->st[j] += bestBary[k] * v[k].st[j];
                out->lm[j] += bestBary[k] * v[k].lm[j];
            }
            for (j = 0; j < 4; j++)
                out->color[j] += bestBary[k] * v[k].color[j];
        }
    }
}


// +1 if the surface's triangles wind counter clockwise about its plane's normal, -1 if clockwise
static float EC_SurfaceWinding(int surfNum) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surfNum].data;
    int i;
    double sum = 0.0;

    // all of them together: the first can be a sliver (a T-junction's), whose own normal points anywhere
    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        vec3_t e1, e2, n;
        VectorSubtract(cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i]].xyz, e1);
        VectorSubtract(cv->verts[cv->indexes[i + 2]].xyz, cv->verts[cv->indexes[i]].xyz, e2);
        CrossProduct(e1, e2, n);
        sum += DotProduct(n, cv->cullPlane.normal);
    }
    return (sum > 0.0) ? 1.0f : -1.0f;
}

/*
=============================================================================
step 4: the chamfers
=============================================================================
*/

typedef struct {
    vec3_t xyz;
    float u;
    int surf;  // surface of the cut line from this point to the next
    float depth;  // how far it sank into the brush, for the shading
    vec3_t normal;
    int cacheSurf, cacheIdx;
} ecStripPt_t;

static int EC_SegCmp(const void* a, const void* b) {
    const ecSeg_t* sa = a;
    const ecSeg_t* sb = b;
    if (sa->edge != sb->edge)
        return sa->edge - sb->edge;
    if (sa->side != sb->side)
        return sa->side - sb->side;
    return (sa->ua < sb->ua) ? -1 : (sa->ua > sb->ua) ? 1 : 0;
}

static void EC_EdgePoint(const ecEdge_t* e, float u, int surf, ecStripPt_t* pt) {
    VectorMA(e->org, u, e->dir, pt->xyz);
    pt->u = u;
    pt->surf = surf;
}

// points of the edge itself from u0 to u1, at u0, at the samples between and at u1
static int EC_EdgeRun(const ecEdge_t* e, float u0, float u1, int surf, ecStripPt_t* pts, int n, int maxPts) {
    int k;

    if (n < maxPts)
        EC_EdgePoint(e, u0, surf, &pts[n++]);
    for (k = 0; k < e->numSamples && n < maxPts - 1; k++) {
        float u = ec.su[e->firstSample + k];
        if (u > u0 + 0.01f && u < u1 - 0.01f)
            EC_EdgePoint(e, u, surf, &pts[n++]);
    }
    if (n < maxPts)
        EC_EdgePoint(e, u1, surf, &pts[n++]);
    return n;
}

/*
The end of a cut line at a corner of the brush, where another stretch of the
same face starts: the two cuts taper to the corner along nearly the same
line, and the one made first leaves the other nothing to cut in its last
piece.  The face is gone there all the same (the two cuts took it between
them), so the line must not go along the edge, as it does where the face
was left whole: the chamfer would stay open between its middle row and the
cut (courtyard, the ramp's corner at -128 176 136, FX-65).  True when, from
u0 to the stretch's end, no cut face of the surface is left along the edge
and another stretch with a band on the surface ends at that corner.
*/
#define EC_CORNER_GAP 6.0f

static qboolean EC_CornerGap(const ecEdge_t* e, int side, int surf, float u0, qboolean atEnd) {
    const ecBuild_t* b;
    const float* normal;
    float uEnd = atEnd ? e->ub : e->ua, um = 0.5f * (u0 + uEnd);
    vec3_t corner, q;
    int i, a0, a1;

    if (surf < 0 || fabs(uEnd - u0) > EC_CORNER_GAP || fabs(uEnd - u0) < 0.05f || e->join[atEnd ? 1 : 0])
        return qfalse;
    VectorMA(e->org, uEnd, e->dir, corner);
    for (i = 0; i < ec.surfNumBands[surf]; i++) {
        const ecEdge_t* o = &ec.edges[ec.bandEdge[ec.surfFirstBand[surf] + i] >> 1];
        vec3_t pa, pb;

        if (o == e || o->dropped)
            continue;
        VectorMA(o->org, o->ua, o->dir, pa);
        VectorMA(o->org, o->ub, o->dir, pb);
        if (DistanceSquared(pa, corner) < 0.01f || DistanceSquared(pb, corner) < 0.01f)
            break;
    }
    if (i == ec.surfNumBands[surf])
        return qfalse;

    // is the face still there, next to the edge, half way to the corner?
    b = &ec.builds[surf];
    normal = ((const srfBspSurface_t*)ec.w->surfaces[surf].data)->cullPlane.normal;
    EC_PlaneAxes(normal, &a0, &a1);
    VectorMA(e->org, um, e->dir, q);
    VectorMA(q, 0.05f, e->t[side], q);
    for (i = 0; i + 2 < b->numFaceIndexes; i += 3) {
        float bary[3];

        if (EC_Bary(b->verts[b->indexes[i]].xyz, b->verts[b->indexes[i + 1]].xyz, b->verts[b->indexes[i + 2]].xyz, q, a0, a1, bary) && bary[0] >= -0.01f &&
            bary[1] >= -0.01f && bary[2] >= -0.01f)
            return qfalse;
    }
    return qtrue;
}

/*
The cut line of one face along an edge, from the pieces the clipping left.
Where there is none (a polygon left whole, or no drawn surface there) the
face reaches the edge, so the line goes along the edge itself: a straight
bridge at depth would fold the chamfer under the other face's cut.  Not at a
corner where the face is gone (EC_CornerGap): there it goes straight to the
stretch's end.
*/
static int EC_PolylineFromSegs(const ecEdge_t* e, int first, int num, ecStripPt_t* pts, int maxPts) {
    int i, n = 0;

    for (i = first; i < first + num && n + 4 <= maxPts; i++) {
        const ecSeg_t* sg = &ec.segs[i];

        if (!n || sg->ua - pts[n - 1].u > 0.01f || Distance(sg->pa, pts[n - 1].xyz) > 0.01f) {
            if (n && sg->ua < pts[n - 1].u - 0.01f)
                continue;  // overlaps what is there
            if (!n && sg->ua > e->ua + 0.01f && EC_CornerGap(e, sg->side, sg->surf, sg->ua, qfalse))
                EC_EdgePoint(e, e->ua, sg->surf, &pts[n++]);
            else if (!n && sg->ua > e->ua + 0.01f)
                n = EC_EdgeRun(e, e->ua, sg->ua, sg->surf, pts, n, maxPts - 3);
            else if (n && sg->ua - pts[n - 1].u > 0.01f)
                n = EC_EdgeRun(e, pts[n - 1].u, sg->ua, pts[n - 1].surf, pts, n, maxPts - 3);
            VectorCopy(sg->pa, pts[n].xyz);
            pts[n].u = sg->ua;
            n++;
        }
        pts[n - 1].surf = sg->surf;
        VectorCopy(sg->pb, pts[n].xyz);
        pts[n].u = sg->ub;
        pts[n].surf = sg->surf;
        n++;
    }
    if (n && n < maxPts && pts[n - 1].u < e->ub - 0.01f && EC_CornerGap(e, ec.segs[first].side, pts[n - 1].surf, pts[n - 1].u, qtrue)) {
        EC_EdgePoint(e, e->ub, pts[n - 1].surf, &pts[n]);
        n++;
    } else if (n && pts[n - 1].u < e->ub - 0.01f)
        n = EC_EdgeRun(e, pts[n - 1].u, e->ub, pts[n - 1].surf, pts, n, maxPts);
    return n;
}

static int EC_SurfAtU(const ecStripPt_t* pts, int n, float u) {
    int i;
    for (i = 0; i + 1 < n; i++) {
        if (u <= pts[i + 1].u)
            return pts[i].surf;
    }
    return pts[n - 1].surf;
}

#define EC_MAX_ROWS 4
#define EC_MAX_ROWPTS 4096

static ecStripPt_t ec_rows[EC_MAX_ROWS][EC_MAX_ROWPTS];

typedef struct {
    int r[3], i[3];  // row and index of each corner
    int zone;
} ecStripTri_t;

static ecStripTri_t ec_tris[EC_MAX_ROWS * EC_MAX_ROWPTS * 2];

static int ec_stripsBuilt, ec_stripsSkipped, ec_stripsPatched, ec_stripTris, ec_stripsNoBackstop;

#define EC_STRIP_BUILT 1
#define EC_STRIP_PATCHED 2
#define EC_STRIP_SKIPPED 4

static void EC_HullSample(int surfNum, const vec3_t p, const vec3_t facing, const vec3_t pivot, ecVert_t* out);

// emits a triangle wound to face dir (in the surface's winding)
static void EC_BackstopTri(int surfNum, const vec3_t a, const vec3_t b2, const vec3_t c, const vec3_t facing) {
    ecBuild_t* b = &ec.builds[surfNum];
    vec3_t e1, e2, n, ccw;
    ecVert_t v[3];
    int idx[3], k;

    VectorSubtract(b2, a, e1);
    VectorSubtract(c, a, e2);
    CrossProduct(e1, e2, n);
    if (DotProduct(n, n) < 1e-8f)
        return;
    VectorNormalize(n);
    if (DotProduct(n, facing) < 0.0f)
        VectorScale(n, -1.0f, n);
    if (r_edgeChipDebug->integer & 32) {
        // checking aid: projected straight, as before FX-58
        EC_SampleSurface(surfNum, a, &v[0]);
        EC_SampleSurface(surfNum, b2, &v[1]);
        EC_SampleSurface(surfNum, c, &v[2]);
    } else {
        EC_HullSample(surfNum, a, n, a, &v[0]);
        EC_HullSample(surfNum, b2, n, a, &v[1]);
        EC_HullSample(surfNum, c, n, a, &v[2]);
    }
    for (k = 0; k < 3; k++)
        idx[k] = EC_BuildVert(b, &v[k], n, 1.0f);
    // n faces the way asked; (a, b, c) winds counter clockwise about it when its cross product agrees
    CrossProduct(e1, e2, ccw);
    if (DotProduct(ccw, n) * EC_SurfaceWinding(surfNum) < 0.0f)
        EC_BuildTri(b, idx[0], idx[2], idx[1]);
    else
        EC_BuildTri(b, idx[0], idx[1], idx[2]);
}

/*
A hull side's texture: the side turned about a point of it (pivot) onto its
surface's plane, then sampled there.  Projected straight, a side across the
surface's plane would get one texture row smeared along it.
*/
static void EC_HullSample(int surfNum, const vec3_t p, const vec3_t facing, const vec3_t pivot, ecVert_t* out) {
    const float* n = ((const srfBspSurface_t*)ec.w->surfaces[surfNum].data)->cullPlane.normal;
    vec3_t d, k, kd, q;
    float c = DotProduct(facing, n), sn;

    VectorSubtract(p, pivot, d);
    CrossProduct(facing, n, k);
    sn = VectorLength(k);
    if (sn > 1e-4f) {
        // Rodrigues: about k, by the angle from facing to n
        VectorScale(k, 1.0f / sn, k);
        CrossProduct(k, d, kd);
        VectorScale(d, c, q);
        VectorMA(q, sn, kd, q);
        VectorMA(q, DotProduct(k, d) * (1.0f - c), k, q);
    } else if (c < 0.0f) {
        // facing away from the surface: half a turn about an axis of its plane
        int a0, a1;
        EC_PlaneAxes(n, &a0, &a1);
        VectorClear(k);
        k[a0] = 1.0f;
        VectorMA(k, -DotProduct(k, n), n, k);
        VectorNormalize(k);
        VectorScale(k, 2.0f * DotProduct(k, d), q);
        VectorSubtract(q, d, q);
    } else {
        VectorCopy(d, q);
    }
    VectorAdd(pivot, q, q);
    EC_SampleSurfaceOn(surfNum, EC_SurfaceBigTri(surfNum), q, out);
    VectorCopy(p, out->xyz);
}

// a hull triangle facing out of the hull, darkened, on one lightmap texel
static void EC_HullTri(int surfNum, const vec3_t a, const vec3_t b2, const vec3_t c, const vec3_t facing, const vec3_t pivot, const vec2_t lm) {
    ecBuild_t* b = &ec.builds[surfNum];
    vec3_t e1, e2, ccw;
    ecVert_t v[3];
    int idx[3], k;

    VectorSubtract(b2, a, e1);
    VectorSubtract(c, a, e2);
    CrossProduct(e1, e2, ccw);
    if (DotProduct(ccw, ccw) < 1e-8f)
        return;
    if (r_edgeChipDebug->integer & 32) {
        // checking aid: the hulls as they were before FX-58 (projected straight), for the audit to find
        EC_SampleSurface(surfNum, a, &v[0]);
        EC_SampleSurface(surfNum, b2, &v[1]);
        EC_SampleSurface(surfNum, c, &v[2]);
    } else {
        EC_HullSample(surfNum, a, facing, pivot, &v[0]);
        EC_HullSample(surfNum, b2, facing, pivot, &v[1]);
        EC_HullSample(surfNum, c, facing, pivot, &v[2]);
    }
    for (k = 0; k < 3; k++) {
        v[k].lm[0] = lm[0];
        v[k].lm[1] = lm[1];
        idx[k] = EC_BuildVert(b, &v[k], facing, 0.5f);
    }
    if (DotProduct(ccw, facing) * EC_SurfaceWinding(surfNum) < 0.0f)
        EC_BuildTri(b, idx[0], idx[2], idx[1]);
    else
        EC_BuildTri(b, idx[0], idx[1], idx[2]);
}

static void EC_BackstopQuad(int surfNum, const vec3_t a, const vec3_t b2, const vec3_t c, const vec3_t d, const vec3_t facing) {
    EC_BackstopTri(surfNum, a, b2, c, facing);
    EC_BackstopTri(surfNum, a, c, d, facing);
}

/*
The V under a stretch: from past the deepest cut on one face, down below the
deepest point of the chamfer, up to past the deepest cut on the other face,
along the whole stretch, closed at both ends.  Its apex is raised until it
is inside solid along the stretch (thin brushes).

Where the brush runs out along the stretch (a wedge, a mitre) the V goes in
pieces, each with its own apex, and only the pieces past the brush are left
out.  Left out whole, nothing stood behind the rest of the stretch: a crack
along it showed what is behind the brush (FX-65: almostlost, 7plus).
*/
#define EC_V_PIECE 4.0f  // the length of the pieces of a V that does not go in whole

// the depth of the apex from u0 to u1, 0 if it is inside solid at none
static float EC_VDepth(const ecEdge_t* e, float u0, float u1, float sinkMax) {
    float depth;
    int tries, end;

    for (depth = sinkMax + 1.0f, tries = 0; tries < 5; tries++, depth *= 0.5f) {
        for (end = 0; end < 3; end++) {
            // (the ends of the stretch can be on the brush's own end face)
            float in = MIN(1.0f, 0.25f * (u1 - u0));
            float u = (end == 0) ? u0 + in : (end == 1) ? 0.5f * (u0 + u1) : u1 - in;
            vec3_t p;
            VectorMA(e->org, u, e->dir, p);
            VectorMA(p, 0.5f * e->vmax[0], e->t[0], p);
            VectorMA(p, 0.5f * e->vmax[1], e->t[1], p);
            VectorMA(p, -depth, e->bis, p);
            if (!EC_PointInSolid(p))
                break;
        }
        if (end == 3)
            return depth;
    }
    return 0.0f;
}

// the V from u0 to u1, in so many pieces; an end is closed where the stretch ends there and does not go on in a neighbour
static void EC_VPieces(const ecEdge_t* e, int surfNum, float u0, float u1, float depth, int pieces) {
    vec3_t A[2], B[2], D[2], E[2], mid, facing, toE, c;
    int end, p;

    for (end = 0; end < 2; end++) {
        float u = end ? u1 : u0;
        VectorMA(e->org, u, e->dir, E[end]);
        // just under the faces, past the deepest cut
        VectorMA(E[end], e->vmax[0] + 1.0f, e->t[0], A[end]);
        VectorMA(A[end], -0.05f, e->n[0], A[end]);
        VectorMA(E[end], e->vmax[1] + 1.0f, e->t[1], B[end]);
        VectorMA(B[end], -0.05f, e->n[1], B[end]);
        VectorMA(E[end], 0.5f * e->vmax[0], e->t[0], D[end]);
        VectorMA(D[end], 0.5f * e->vmax[1], e->t[1], D[end]);
        VectorMA(D[end], -depth, e->bis, D[end]);
    }

    // the two sides of the V face the edge
    VectorAdd(E[0], E[1], mid);
    VectorScale(mid, 0.5f, mid);
    VectorAdd(A[0], A[1], c);
    VectorAdd(c, D[0], c);
    VectorAdd(c, D[1], c);
    VectorScale(c, 0.25f, c);
    VectorSubtract(mid, c, toE);
    VectorAdd(B[0], B[1], c);
    VectorAdd(c, D[0], c);
    VectorAdd(c, D[1], c);
    VectorScale(c, 0.25f, c);
    VectorSubtract(mid, c, facing);
    for (p = 0; p < pieces; p++) {
        float f0 = (float)p / pieces, f1 = (float)(p + 1) / pieces;
        vec3_t a0, a1, b0, b1, d0, d1;

        VectorLerp(A[0], A[1], f0, a0);
        VectorLerp(A[0], A[1], f1, a1);
        VectorLerp(B[0], B[1], f0, b0);
        VectorLerp(B[0], B[1], f1, b1);
        VectorLerp(D[0], D[1], f0, d0);
        VectorLerp(D[0], D[1], f1, d1);
        EC_BackstopQuad(surfNum, a0, a1, d1, d0, toE);
        EC_BackstopQuad(surfNum, b0, b1, d1, d0, facing);
    }
    // the ends face into the stretch (none where it goes on in a neighbour: the notch is open there, the end would stand across it)
    if (u0 <= e->ua && !e->join[0])
        EC_BackstopQuad(surfNum, E[0], A[0], D[0], B[0], e->dir);
    VectorScale(e->dir, -1.0f, facing);
    if (u1 >= e->ub && !e->join[1])
        EC_BackstopQuad(surfNum, E[1], A[1], D[1], B[1], facing);
}

static void EC_StripBackstop(const ecEdge_t* e, int surfNum) {
    float sinkMax = 0.0f, depth;
    int k, pieces, built = 0;

    if (surfNum < 0)
        return;
    for (k = 0; k < e->numSamples; k++)
        sinkMax = MAX(sinkMax, MAX(ec.sr[e->firstSample + k], ec.sr2[e->firstSample + k]));
    pieces = (int)Com_Clamp(2.0f, 256.0f, ceil((e->ub - e->ua) / EC_V_PIECE));

    depth = EC_VDepth(e, e->ua, e->ub, sinkMax);
    if (depth > 0.0f) {
        vec3_t A[2], B[2], D[2];
        int end;

        // whole where all of it is hidden; a corner of it past the brush, and the pieces that are hidden still go in
        for (end = 0; end < 2; end++) {
            vec3_t E;
            VectorMA(e->org, end ? e->ub : e->ua, e->dir, E);
            VectorMA(E, e->vmax[0] + 1.0f, e->t[0], A[end]);
            VectorMA(A[end], -0.05f, e->n[0], A[end]);
            VectorMA(E, e->vmax[1] + 1.0f, e->t[1], B[end]);
            VectorMA(B[end], -0.05f, e->n[1], B[end]);
            VectorMA(E, 0.5f * e->vmax[0], e->t[0], D[end]);
            VectorMA(D[end], 0.5f * e->vmax[1], e->t[1], D[end]);
            VectorMA(D[end], -depth, e->bis, D[end]);
        }
        if (EC_NetPointsHidden(A[0], A[1], D[1]) && EC_NetPointsHidden(A[0], D[1], D[0]) && EC_NetPointsHidden(B[0], B[1], D[1]) &&
            EC_NetPointsHidden(B[0], D[1], D[0]))
            pieces = 1;
        EC_VPieces(e, surfNum, e->ua, e->ub, depth, pieces);
        return;
    }

    // no apex serves the whole stretch: each piece with its own
    for (k = 0; k < pieces; k++) {
        float u0 = e->ua + (e->ub - e->ua) * k / pieces, u1 = (k == pieces - 1) ? e->ub : e->ua + (e->ub - e->ua) * (k + 1) / pieces;

        depth = EC_VDepth(e, u0, u1, sinkMax);
        if (depth > 0.0f) {
            EC_VPieces(e, surfNum, u0, u1, depth, 1);
            built++;
        }
    }
    if (!built)
        ec_stripsNoBackstop++;
}

static void EC_BuildStrip(int edge, int firstSeg[2], int numSeg[2]) {
    const ecEdge_t* e = &ec.edges[edge];
    int rowN[EC_MAX_ROWS];
    int numRows = (ec.level >= 2) ? 4 : 3;
    int s, r, k, numTris = 0, t, firstSurf = -1;
    vec3_t w, ref;
    qboolean flip;

    rowN[0] = EC_PolylineFromSegs(e, firstSeg[0], numSeg[0], ec_rows[0], EC_MAX_ROWPTS);
    rowN[numRows - 1] = EC_PolylineFromSegs(e, firstSeg[1], numSeg[1], ec_rows[numRows - 1], EC_MAX_ROWPTS);
    if (rowN[0] < 2 && rowN[numRows - 1] < 2) {
        ec.edges[edge].stripKind = EC_STRIP_SKIPPED;
        return;
    }

    // a face that was not cut (none of its surfaces reached): close against the edge itself
    for (s = 0; s < 2; s++) {
        int row = s ? numRows - 1 : 0;
        int other = s ? 0 : numRows - 1;

        if (rowN[row] >= 2)
            continue;
        rowN[row] = MIN(e->numSamples, EC_MAX_ROWPTS);
        for (k = 0; k < rowN[row]; k++) {
            ecStripPt_t* pt = &ec_rows[row][k];
            VectorMA(e->org, ec.su[e->firstSample + k], e->dir, pt->xyz);
            pt->u = ec.su[e->firstSample + k];
            pt->surf = EC_SurfAtU(ec_rows[other], rowN[other], pt->u);
        }
        ec.edges[edge].stripKind |= EC_STRIP_PATCHED;
    }
    for (k = 0; k < rowN[0]; k++)
        ec_rows[0][k].depth = 0.0f;
    for (k = 0; k < rowN[numRows - 1]; k++)
        ec_rows[numRows - 1][k].depth = 0.0f;

    // the rows between, sunk into the brush
    for (r = 1; r < numRows - 1; r++) {
        float f = (float)r / (float)(numRows - 1);
        const float* sr = (r == 1) ? ec.sr : ec.sr2;

        rowN[r] = MIN(e->numSamples, EC_MAX_ROWPTS);
        for (k = 0; k < rowN[r]; k++) {
            int si = e->firstSample + k;
            ecStripPt_t* pt = &ec_rows[r][k];
            float sink = sr[si];

            // a single middle row sinks fully, two rows a bit less
            if (numRows > 3)
                sink *= 0.8f;
            // but never under a face past its cut line: the chamfer would fold back on itself
            {
                vec3_t base;
                int j;

                VectorScale(e->t[0], (1.0f - f) * ec.sd[0][si], base);
                VectorMA(base, f * ec.sd[1][si], e->t[1], base);
                for (j = 0; j < 2; j++) {
                    float toward = -DotProduct(e->bis, e->t[j]);  // how much sinking moves along the face
                    if (toward > 0.01f)
                        sink = MIN(sink, MAX(0.0f, 0.9f * (ec.sd[j][si] - DotProduct(base, e->t[j])) / toward));
                }
            }
            VectorMA(e->org, ec.su[si], e->dir, pt->xyz);
            VectorMA(pt->xyz, (1.0f - f) * ec.sd[0][si], e->t[0], pt->xyz);
            VectorMA(pt->xyz, f * ec.sd[1][si], e->t[1], pt->xyz);
            VectorMA(pt->xyz, -sink, e->bis, pt->xyz);
            pt->u = ec.su[si];
            pt->surf = -1;
            pt->depth = sink / MAX(MAX(ec.sd[0][si], ec.sd[1][si]), 0.5f);
        }
    }

    // zipper each pair of rows along the edge
    for (r = 0; r + 1 < numRows; r++) {
        int i = 0, j = 0, na = rowN[r], nb = rowN[r + 1];
        ecStripPt_t* A = ec_rows[r];
        ecStripPt_t* B = ec_rows[r + 1];

        while ((i < na - 1 || j < nb - 1) && numTris < (int)ARRAY_LEN(ec_tris)) {
            ecStripTri_t* tri = &ec_tris[numTris];
            qboolean advanceA;

            if (i >= na - 1)
                advanceA = qfalse;
            else if (j >= nb - 1)
                advanceA = qtrue;
            else
                advanceA = (A[i + 1].u <= B[j + 1].u);

            tri->zone = r;
            tri->r[0] = r;
            tri->i[0] = i;
            tri->r[1] = r + 1;
            tri->i[1] = j;
            if (advanceA) {
                tri->r[2] = r;
                tri->i[2] = i + 1;
                i++;
            } else {
                tri->r[2] = r + 1;
                tri->i[2] = j + 1;
                j++;
            }
            if (EC_TriArea2(ec_rows[tri->r[0]][tri->i[0]].xyz, ec_rows[tri->r[1]][tri->i[1]].xyz, ec_rows[tri->r[2]][tri->i[2]].xyz) > 1e-8f)
                numTris++;
        }
    }

    // facing out of the brush: (row r -> row r+1) x (along the edge)
    VectorSubtract(e->t[1], e->t[0], w);
    CrossProduct(w, e->dir, ref);
    flip = DotProduct(ref, e->bis) < 0.0f;

    // smooth normals
    for (r = 0; r < numRows; r++) {
        for (k = 0; k < rowN[r]; k++) {
            VectorClear(ec_rows[r][k].normal);
            ec_rows[r][k].cacheSurf = -1;
        }
    }
    for (t = 0; t < numTris; t++) {
        ecStripTri_t* tri = &ec_tris[t];
        float* p0 = ec_rows[tri->r[0]][tri->i[0]].xyz;
        float* p1 = ec_rows[tri->r[1]][tri->i[1]].xyz;
        float* p2 = ec_rows[tri->r[2]][tri->i[2]].xyz;
        vec3_t e1, e2, n;
        int c;

        VectorSubtract(p1, p0, e1);
        VectorSubtract(p2, p0, e2);
        CrossProduct(e1, e2, n);
        if (flip)
            VectorScale(n, -1.0f, n);
        for (c = 0; c < 3; c++)
            VectorAdd(ec_rows[tri->r[c]][tri->i[c]].normal, n, ec_rows[tri->r[c]][tri->i[c]].normal);
    }
    for (r = 0; r < numRows; r++) {
        for (k = 0; k < rowN[r]; k++) {
            if (VectorNormalize(ec_rows[r][k].normal) < 1e-8f)
                VectorCopy(e->bis, ec_rows[r][k].normal);
        }
    }

    // each half of the chamfer goes to the surface of its face
    for (t = 0; t < numTris; t++) {
        ecStripTri_t* tri = &ec_tris[t];
        qboolean top = (tri->zone < (numRows - 1 + 1) / 2);
        const ecStripPt_t* line = top ? ec_rows[0] : ec_rows[numRows - 1];
        int lineN = top ? rowN[0] : rowN[numRows - 1];
        float u = (ec_rows[tri->r[0]][tri->i[0]].u + ec_rows[tri->r[1]][tri->i[1]].u + ec_rows[tri->r[2]][tri->i[2]].u) / 3.0f;
        int surfNum = EC_SurfAtU(line, lineN, u);
        ecBuild_t* b;
        const float* nf;
        int idx[3], c;

        if (surfNum < 0)
            continue;
        if (firstSurf < 0)
            firstSurf = surfNum;
        b = &ec.builds[surfNum];
        nf = ((srfBspSurface_t*)ec.w->surfaces[surfNum].data)->cullPlane.normal;

        for (c = 0; c < 3; c++) {
            ecStripPt_t* pt = &ec_rows[tri->r[c]][tri->i[c]];

            if (pt->cacheSurf != surfNum) {
                ecVert_t v;
                vec3_t L;
                float lamC, lamF, shade;

                EC_SampleSurface(surfNum, pt->xyz, &v);
                VectorCopy(nf, L);
                R_LightDirForPoint(pt->xyz, L, (float*)nf, ec.w);
                lamC = 0.55f + 0.45f * DotProduct(pt->normal, L);
                lamF = 0.55f + 0.45f * DotProduct(nf, L);
                shade = lamC / MAX(lamF, 0.1f);
                shade *= 0.92f * (1.0f - 0.3f * Com_Clamp(0.0f, 1.0f, pt->depth));
                shade = Com_Clamp(0.35f, 1.0f, shade);

                pt->cacheSurf = surfNum;
                pt->cacheIdx = EC_BuildVert(b, &v, pt->normal, shade);
            }
            idx[c] = pt->cacheIdx;
        }

        /*
        Wound like the surface's own triangles (the map's front faces are
        clockwise).  Every zipper triangle has the same orientation in the
        strip's (along the edge, across the rows) parameters, so one decision
        holds for the whole strip: a triangle's own normal can point anywhere
        when it is a sliver.
        */
        if ((flip ? -1.0f : 1.0f) * EC_SurfaceWinding(surfNum) < 0.0f)
            EC_BuildTri(b, idx[0], idx[2], idx[1]);
        else
            EC_BuildTri(b, idx[0], idx[1], idx[2]);
    }

    ec.edges[edge].stripSurf = firstSurf;

    // every surface cut along this edge or holding a piece of its chamfer is a partner of the others
    {
        int surfs[64], numSurfs = 0, a, b2;

        for (s = 0; s < 2; s++) {
            for (k = 0; k < numSeg[s]; k++) {
                int sn = ec.segs[firstSeg[s] + k].surf;
                for (a = 0; a < numSurfs && surfs[a] != sn; a++)
                    ;
                if (a == numSurfs && numSurfs < (int)ARRAY_LEN(surfs))
                    surfs[numSurfs++] = sn;
            }
        }
        for (r = 0; r < numRows; r += numRows - 1) {
            for (k = 0; k < rowN[r]; k++) {
                int sn = ec_rows[r][k].surf;
                if (sn < 0)
                    continue;
                for (a = 0; a < numSurfs && surfs[a] != sn; a++)
                    ;
                if (a == numSurfs && numSurfs < (int)ARRAY_LEN(surfs))
                    surfs[numSurfs++] = sn;
            }
        }
        // and the surface that carries the inner hull of the stretch's own brush: the hull stands behind this
        // chamfer, so it is drawn whenever one of these is, also when its own surface is culled in the view
        for (s = 0; s < 2 && ec_hullSurf; s++) {
            int sn = ec_hullSurf[ec.bsides[e->side[s]].brush];
            if (sn < 0)
                continue;
            for (a = 0; a < numSurfs && surfs[a] != sn; a++)
                ;
            if (a == numSurfs && numSurfs < (int)ARRAY_LEN(surfs))
                surfs[numSurfs++] = sn;
        }
        EC_GROW(ec.pairs, ec.numPairs, ec.maxPairs, 2 * numSurfs * numSurfs);
        for (a = 0; a < numSurfs; a++) {
            for (b2 = 0; b2 < numSurfs; b2++) {
                if (a == b2)
                    continue;
                ec.pairs[ec.numPairs++] = surfs[a];
                ec.pairs[ec.numPairs++] = surfs[b2];
            }
        }
    }

    ec.edges[edge].stripKind |= EC_STRIP_BUILT;
}

/*
=============================================================================
curved rims

A rounded corner is made of curves: a quarter of a cylinder for the wall and
a flat fan for the floor on top.  The edge between the two is as sharp as a
brush edge, but it belongs to no brush, so it stayed smooth next to the
chipped edges around it.

Here every convex crease between two curves is chipped too.  The curves are
meshes already, so nothing is clipped: the vertexes of both along the crease
move back along their own surface by the same noisy depths a brush edge
gets, the triangles on the crease are fanned to follow the profile between
two mesh vertexes, and a chamfer closes the gap.  The depth goes to zero at
both ends of the crease and wherever another surface touches it.
=============================================================================
*/

#define EC_RIM_HASH 65536
#define EC_RIM_WELD 16.0f
#define EC_RIM_MAX_CHAIN 1024

typedef struct {
    int a, b;  // welded vertexes, a < b
    int surf[2], tri[2];
    int num;  // triangles on it
    int isRim, visited;
    int rim, seg;  // its crease and piece, -1 none
    int next;
} ecRimEdge_t;

typedef struct {
    int firstSeg, numSegs;
    int firstSample, numSamples;
    unsigned seed;
} ecRim_t;

// between two mesh vertexes
typedef struct {
    int v[2];
    int surf[2];  // a crease can go on between the next two curves (the two halves of an arch)
    int tri[2];
    vec3_t n[2], in[2];
    float h[2];  // how far each triangle goes from the crease
    float len;
    int base;  // its first sample, from the crease's first
} ecRimSeg_t;

typedef struct {
    vec3_t p, in[2], n[2], bis;
    float u, d[2], chip;
    vec3_t pos[2];
    int seg, ki;
    int fixed;  // an end that goes on from a block's stretch: the rows between as the stretch has them
    vec3_t mid[2];
    float midDepth[2];
} ecRimSample_t;

// a crease as found, before the stretches: its mesh vertexes and edges
typedef struct {
    int firstV, n;
    int joint[2];  // ec_rimJoints at its first and last vertex, -1 none
} ecRimChain_t;

/*
A crease that starts where a block's stretch ends, in line with it and
between curves that go on in the planes of its two faces: the stretch does
not taper there and the crease starts as deep, with the same cut.
*/
typedef struct {
    int chain, end;
    int edge, which;  // the stretch and its end (0 ua, 1 ub)
    int face[2];      // the stretch's face each side of the crease goes on from
    float cap[2];     // how deep the curves let the cut be there
    float d[2];
    int open;
} ecRimJoint_t;

static ecRimJoint_t* ec_rimJoints;
static int ec_numRimJoints, ec_maxRimJoints;

// the notch's section where a stretch goes on in a crease: the edge's point, the cut on one face, the rows between, the cut on the other
typedef struct {
    vec3_t pts[5];
    int n;
    vec3_t dir;
} ecRimLid_t;

typedef struct {
    vec3_t xyz, normal;
    float depth;
    int idx[2], idxSurf[2];
} ecRimPt_t;

static struct {
    int (*wq)[3];
    vec3_t* wpos;
    int* wnext;
    int numW, maxW, maxWp, maxWn;
    int whead[EC_RIM_HASH];
    ecRimEdge_t* edges;
    int numEdges, maxEdges;
    int ehead[EC_RIM_HASH];
    int** widx;  // welded vertex of each vertex of each curve
    int numWidx;
    ecRim_t* rims;
    int numRims, maxRims;
    ecRimSeg_t* segs;
    int numSegs, maxSegs;
    ecRimSample_t* samples;
    int numSamples, maxSamples;
    int* vRim;
    int* vSample;
    int* vSeg;  // the piece that starts at the vertex (the one before ends there)
    byte* vEnd;  // an end of a crease: both curves take the welded position there
    byte* vDeg;  // creases at the vertex (2 and more: 2)
    ecRimChain_t* chains;
    int numChains, maxChains;
    int* chainV;
    int numChainV, maxChainV;
    int* chainE;
    int numChainE, maxChainE;
    ecRimLid_t* lids;  // the open end of each joined crease
    int numLids, maxLids;
    int numHeld, numTris, numSlid, numPinned, numJoined, numLidFaces;
    float length;
} ecr;

static int EC_RimWeld(const float* p) {
    int q[3], i;
    unsigned h;

    for (i = 0; i < 3; i++)
        q[i] = (int)floor(p[i] * EC_RIM_WELD + 0.5f);
    h = EC_Hash((unsigned)q[0] * 73856093U ^ (unsigned)q[1] * 19349663U ^ (unsigned)q[2] * 83492791U) & (EC_RIM_HASH - 1);
    for (i = ecr.whead[h]; i >= 0; i = ecr.wnext[i]) {
        if (ecr.wq[i][0] == q[0] && ecr.wq[i][1] == q[1] && ecr.wq[i][2] == q[2])
            return i;
    }
    EC_GROW(ecr.wq, ecr.numW, ecr.maxW, 1);
    EC_GROW(ecr.wpos, ecr.numW, ecr.maxWp, 1);
    EC_GROW(ecr.wnext, ecr.numW, ecr.maxWn, 1);
    VectorCopy(q, ecr.wq[ecr.numW]);
    VectorCopy(p, ecr.wpos[ecr.numW]);
    ecr.wnext[ecr.numW] = ecr.whead[h];
    ecr.whead[h] = ecr.numW;
    return ecr.numW++;
}

static unsigned EC_RimEdgeHash(int a, int b) {
    return EC_Hash((unsigned)a * 2654435761U ^ EC_Hash((unsigned)b)) & (EC_RIM_HASH - 1);
}

static int EC_RimEdgeFind(int a, int b) {
    int i;

    if (a > b) {
        int t = a;
        a = b;
        b = t;
    }
    for (i = ecr.ehead[EC_RimEdgeHash(a, b)]; i >= 0; i = ecr.edges[i].next) {
        if (ecr.edges[i].a == a && ecr.edges[i].b == b)
            return i;
    }
    return -1;
}

static void EC_RimEdgeAdd(int a, int b, int surf, int tri) {
    ecRimEdge_t* e;
    unsigned h;
    int i;

    if (a == b)
        return;
    if (a > b) {
        int t = a;
        a = b;
        b = t;
    }
    i = EC_RimEdgeFind(a, b);
    if (i >= 0) {
        e = &ecr.edges[i];
        if (e->num < 2) {
            e->surf[e->num] = surf;
            e->tri[e->num] = tri;
        }
        e->num++;
        return;
    }
    EC_GROW(ecr.edges, ecr.numEdges, ecr.maxEdges, 1);
    e = &ecr.edges[ecr.numEdges];
    Com_Memset(e, 0, sizeof(*e));
    e->a = a;
    e->b = b;
    e->surf[0] = surf;
    e->tri[0] = tri;
    e->num = 1;
    e->rim = e->seg = -1;
    h = EC_RimEdgeHash(a, b);
    e->next = ecr.ehead[h];
    ecr.ehead[h] = ecr.numEdges++;
}

// a triangle's outward normal (the map's front faces are clockwise); qfalse: no area
static qboolean EC_RimTriNormal(int surf, int tri, vec3_t n) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surf].data;
    vec3_t e1, e2;

    VectorSubtract(cv->verts[cv->indexes[tri + 1]].xyz, cv->verts[cv->indexes[tri]].xyz, e1);
    VectorSubtract(cv->verts[cv->indexes[tri + 2]].xyz, cv->verts[cv->indexes[tri]].xyz, e2);
    CrossProduct(e2, e1, n);
    return VectorNormalize(n) > 1e-4f;
}

// the vertex of a triangle that is not on the edge a-b
static const float* EC_RimApex(int surf, int tri, int a, int b) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surf].data;
    int k;

    for (k = 0; k < 3; k++) {
        int w = ecr.widx[surf][cv->indexes[tri + k]];
        if (w != a && w != b)
            return cv->verts[cv->indexes[tri + k]].xyz;
    }
    return NULL;
}

static qboolean EC_RimSurfaceOk(const msurface_t* surf) {
    const shader_t* sh = surf->shader;
    const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
    int s;

    if (!cv || cv->surfaceType != SF_GRID || cv->numIndexes < 3 || !cv->verts || !cv->indexes)
        return qfalse;
    if (!sh || sh->defaultShader || sh->isSky || sh->isPortal || sh->polygonOffset || sh->sort != SS_OPAQUE)
        return qfalse;
    if (sh->cullType == CT_TWO_SIDED || ShaderRequiresCPUDeforms(sh) || sh->numDeforms)
        return qfalse;
    if (sh->surfaceFlags & (SURF_NODRAW | SURF_SKY))
        return qfalse;
    if (!sh->stages[0])
        return qfalse;
    for (s = 0; s < MAX_SHADER_STAGES && sh->stages[s]; s++) {
        if (sh->stages[s]->stateBits & GLS_ATEST_BITS)
            return qfalse;
    }
    return qtrue;
}

// texture, lightmap, colour and normal of a point in the plane of one of a curve's triangles
static void EC_RimAttr(int surf, int tri, const vec3_t p, ecVert_t* out, vec3_t normal) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surf].data;
    const srfVert_t* v[3];
    vec3_t e1, e2, ep;
    float d11, d12, d22, d1p, d2p, den, b[3];
    int k, j;

    for (k = 0; k < 3; k++)
        v[k] = &cv->verts[cv->indexes[tri + k]];
    VectorSubtract(v[1]->xyz, v[0]->xyz, e1);
    VectorSubtract(v[2]->xyz, v[0]->xyz, e2);
    VectorSubtract(p, v[0]->xyz, ep);
    d11 = DotProduct(e1, e1);
    d12 = DotProduct(e1, e2);
    d22 = DotProduct(e2, e2);
    d1p = DotProduct(ep, e1);
    d2p = DotProduct(ep, e2);
    den = d11 * d22 - d12 * d12;
    if (den < 1e-10f) {
        b[1] = b[2] = 0.0f;
    } else {
        b[1] = Com_Clamp(-2.0f, 3.0f, (d22 * d1p - d12 * d2p) / den);
        b[2] = Com_Clamp(-2.0f, 3.0f, (d11 * d2p - d12 * d1p) / den);
    }
    b[0] = 1.0f - b[1] - b[2];

    Com_Memset(out, 0, sizeof(*out));
    VectorCopy(p, out->xyz);
    VectorClear(normal);
    for (k = 0; k < 3; k++) {
        vec3_t n;

        for (j = 0; j < 2; j++) {
            out->st[j] += b[k] * v[k]->st[j];
            out->lm[j] += b[k] * v[k]->lightmap[j];
        }
        for (j = 0; j < 4; j++)
            out->color[j] += b[k] * v[k]->color[j] / 65535.0f;
        R_VaoUnpackNormal(n, (int16_t*)v[k]->normal);
        VectorMA(normal, b[k], n, normal);
    }
    if (VectorNormalize(normal) < 1e-4f)
        EC_RimTriNormal(surf, tri, normal);
}

// the samples another surface touches: chipping there would open a slit
static void EC_RimTouch(const ecRimSeg_t* sg, int numSegs, const ecRimSample_t* sm, int n, byte* held) {
    vec3_t mins, maxs;
    int s, i, j, k;

    ClearBounds(mins, maxs);
    for (j = 0; j < n; j++)
        AddPointToBounds(sm[j].p, mins, maxs);
    for (k = 0; k < 3; k++) {
        mins[k] -= 1.0f;
        maxs[k] += 1.0f;
    }

    for (s = 0; s < ec.w->numsurfaces; s++) {
        const msurface_t* surf = &ec.w->surfaces[s];
        const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
        const shader_t* sh = surf->shader;

        if (!cv)
            continue;
        for (k = 0; k < numSegs && sg[k].surf[0] != s && sg[k].surf[1] != s; k++)
            ;
        if (k < numSegs)
            continue;
        if ((cv->surfaceType != SF_GRID && cv->surfaceType != SF_TRIANGLES && cv->surfaceType != SF_FACE) || !cv->verts || !cv->indexes)
            continue;
        if (!sh || sh->isSky || (sh->surfaceFlags & (SURF_NODRAW | SURF_SKY)))
            continue;
        if (!EC_BoxesTouch(mins, maxs, surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]))
            continue;
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            const float* a;
            const float* b;
            const float* c;
            vec3_t tmins, tmaxs;

            if (cv->indexes[i] >= (glIndex_t)cv->numVerts || cv->indexes[i + 1] >= (glIndex_t)cv->numVerts || cv->indexes[i + 2] >= (glIndex_t)cv->numVerts)
                continue;
            a = cv->verts[cv->indexes[i]].xyz;
            b = cv->verts[cv->indexes[i + 1]].xyz;
            c = cv->verts[cv->indexes[i + 2]].xyz;
            ClearBounds(tmins, tmaxs);
            AddPointToBounds(a, tmins, tmaxs);
            AddPointToBounds(b, tmins, tmaxs);
            AddPointToBounds(c, tmins, tmaxs);
            if (!EC_BoxesTouch(mins, maxs, tmins, tmaxs))
                continue;
            for (j = 0; j < n; j++) {
                if (!held[j] && EC_PointTriDist2(sm[j].p, a, b, c) < EC_TOUCH_RADIUS * EC_TOUCH_RADIUS)
                    held[j] = 1;
            }
        }
    }
}

// the direction of a crease's mesh vertex i: between its two pieces
static void EC_RimVertexDir(const ecRimSeg_t* sg, int numSegs, int i, int s, qboolean normal, vec3_t out) {
    VectorClear(out);
    if (i > 0)
        VectorAdd(out, normal ? sg[i - 1].n[s] : sg[i - 1].in[s], out);
    if (i < numSegs)
        VectorAdd(out, normal ? sg[i].n[s] : sg[i].in[s], out);
    VectorNormalize(out);
}

/*
Where a crease goes on from one curve into the next, the border between the
two runs away from the crease's vertex.  The two curves need not have the
same vertexes along it (one row of triangles against two): moved sideways,
the vertex would open a wedge between them.  So it moves along the border,
if that is one straight line for both, and stays where it is otherwise.
qfalse: stays.
*/
static qboolean EC_RimBorderDir(int v, int s1, int s2, int vPrev, int vNext, const vec3_t inward, vec3_t dir, float* cap) {
    int pass, i, k, num = 0;
    qboolean matched = qfalse;

    *cap = 1e9f;
    VectorClear(dir);
    for (pass = 0; pass < 2; pass++) {
        int surf = pass ? s2 : s1;
        const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surf].data;

        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            for (k = 0; k < 3; k++) {
                int w = ecr.widx[surf][cv->indexes[i + k]], j;

                if (w != v)
                    continue;
                for (j = 1; j < 3; j++) {
                    int x = ecr.widx[surf][cv->indexes[i + (k + j) % 3]];
                    int e;
                    const ecRimEdge_t* ed;
                    vec3_t d;
                    float len;

                    if (x == v || x == vPrev || x == vNext)
                        continue;
                    e = EC_RimEdgeFind(v, x);
                    if (e < 0)
                        return qfalse;
                    ed = &ecr.edges[e];
                    if (ed->num == 2 && ed->surf[0] == surf && ed->surf[1] == surf)
                        continue;  // inside the curve
                    if (ed->num == 2 && ((ed->surf[0] == s1 && ed->surf[1] == s2) || (ed->surf[0] == s2 && ed->surf[1] == s1))) {
                        matched = qtrue;  // the two curves share it: both move its end alike
                        continue;
                    }
                    if (ed->num != 1)
                        return qfalse;  // another curve's, or more than two triangles
                    VectorSubtract(ecr.wpos[x], ecr.wpos[v], d);
                    len = VectorNormalize(d);
                    if (len < 0.5f)
                        return qfalse;
                    if (num && DotProduct(d, dir) < 0.9995f)
                        return qfalse;
                    if (!num)
                        VectorCopy(d, dir);
                    *cap = MIN(*cap, 0.45f * len);
                    num++;
                }
            }
        }
    }
    if (!num) {
        if (!matched)
            return qfalse;
        VectorCopy(inward, dir);
        return qtrue;
    }
    return DotProduct(dir, inward) > 0.5f;
}

// the pieces of a crease; qfalse: a triangle of it has no third vertex
static qboolean EC_RimSegs(const int* V, const int* E, int n, ecRimSeg_t* sg, float* lenOut, int* totalOut) {
    float step = (ec.level >= 2) ? 2.0f : 4.0f;
    int k, s, total = 0;
    float len = 0.0f;

    for (k = 0; k < n; k++) {
        const ecRimEdge_t* e = &ecr.edges[E[k]];
        int sa = (e->surf[0] < e->surf[1]) ? 0 : 1;
        vec3_t t;

        if (k > 0) {
            // the same side as in the piece before: the one facing the same way
            vec3_t n0, n1;
            EC_RimTriNormal(e->surf[0], e->tri[0], n0);
            EC_RimTriNormal(e->surf[1], e->tri[1], n1);
            sa = (DotProduct(n0, sg[k - 1].n[0]) + DotProduct(n1, sg[k - 1].n[1]) >= DotProduct(n1, sg[k - 1].n[0]) + DotProduct(n0, sg[k - 1].n[1])) ? 0 : 1;
        }
        sg[k].v[0] = V[k];
        sg[k].v[1] = V[k + 1];
        sg[k].surf[0] = e->surf[sa];
        sg[k].surf[1] = e->surf[sa ^ 1];
        sg[k].tri[0] = e->tri[sa];
        sg[k].tri[1] = e->tri[sa ^ 1];
        VectorSubtract(ecr.wpos[V[k + 1]], ecr.wpos[V[k]], t);
        sg[k].len = VectorNormalize(t);
        for (s = 0; s < 2; s++) {
            const float* apex = EC_RimApex(sg[k].surf[s], sg[k].tri[s], V[k], V[k + 1]);
            vec3_t d;

            EC_RimTriNormal(sg[k].surf[s], sg[k].tri[s], sg[k].n[s]);
            CrossProduct(sg[k].n[s], t, sg[k].in[s]);
            VectorNormalize(sg[k].in[s]);
            if (!apex)
                return qfalse;
            VectorSubtract(apex, ecr.wpos[V[k]], d);
            if (DotProduct(d, sg[k].in[s]) < 0.0f)
                VectorScale(sg[k].in[s], -1.0f, sg[k].in[s]);
            sg[k].h[s] = DotProduct(d, sg[k].in[s]);
        }
        sg[k].base = total;
        total += MAX(1, (int)ceil(sg[k].len / step));
        len += sg[k].len;
    }
    *lenOut = len;
    *totalOut = total + 1;
    return qtrue;
}

// the joint a crease's end has with a stretch, if the stretch still carries its cut there
static const ecRimJoint_t* EC_RimJointOf(const ecRimChain_t* ch, int end) {
    const ecRimJoint_t* J;
    const ecEdge_t* A;

    if (!ch || ch->joint[end] < 0)
        return NULL;
    J = &ec_rimJoints[ch->joint[end]];
    A = &ec.edges[J->edge];
    return (J->open && !A->dropped && A->join[J->which]) ? J : NULL;
}

// one crease, from mesh vertex to mesh vertex: its depth profile
static void EC_RimChain(const ecRimChain_t* ch, const int* V, const int* E, int n) {
    float step = (ec.level >= 2) ? 2.0f : 4.0f;
    float cell = (ec.level >= 2) ? 20.0f : 28.0f;
    float chipChance = (ec.level >= 2) ? 0.5f : 0.35f;
    int k, s, j, total = 0, firstSeg = ecr.numSegs, firstSample = ecr.numSamples, numHeld = 0;
    float len = 0.0f, u, vmax = 0.0f;
    ecRimSeg_t* sg;
    ecRimSample_t* sm;
    ecRim_t* rim;
    byte* held;
    float* dist;
    unsigned seed;
    vec3_t (*odir)[2];
    float (*ocap)[2];
    byte (*oset)[2];
    const ecRimJoint_t* joint[2];

    joint[0] = EC_RimJointOf(ch, 0);
    joint[1] = EC_RimJointOf(ch, 1);
    EC_GROW(ecr.segs, ecr.numSegs, ecr.maxSegs, n);
    sg = ecr.segs + firstSeg;
    if (!EC_RimSegs(V, E, n, sg, &len, &total))
        return;
    if (len < 3.0f * EC_TAPER)
        return;

    EC_GROW(ecr.samples, ecr.numSamples, ecr.maxSamples, total);
    sm = ecr.samples + firstSample;
    held = malloc(total);
    dist = malloc(total * sizeof(float));
    Com_Memset(held, 0, total);

    // the vertexes where it goes on into the next curve
    odir = calloc(n + 1, sizeof(*odir));
    ocap = calloc(n + 1, sizeof(*ocap));
    oset = calloc(n + 1, sizeof(*oset));
    sg = ecr.segs + firstSeg;
    for (k = 1; k < n; k++) {
        for (s = 0; s < 2; s++) {
            vec3_t inward;

            if (sg[k - 1].surf[s] == sg[k].surf[s])
                continue;
            EC_RimVertexDir(sg, n, k, s, qfalse, inward);
            if (EC_RimBorderDir(V[k], sg[k - 1].surf[s], sg[k].surf[s], V[k - 1], V[k + 1], inward, odir[k][s], &ocap[k][s]))
                oset[k][s] = 1, ecr.numSlid++;
            else
                held[sg[k].base] = 1, ecr.numPinned++;
        }
    }
    for (k = 0; k < 2; k++) {
        if (joint[k]) {
            const ecEdge_t* A = &ec.edges[joint[k]->edge];
            for (s = 0; s < 2; s++) {
                VectorCopy(A->t[joint[k]->face[s]], odir[k ? n : 0][s]);
                ocap[k ? n : 0][s] = joint[k]->d[s];
                oset[k ? n : 0][s] = 1;
            }
        }
    }

    // the same noise whichever end the crease was walked from
    {
        const int* qa = ecr.wq[V[0]];
        const int* qb = ecr.wq[V[n]];
        seed = EC_Hash((unsigned)(qa[0] + qb[0]) * 73856093U ^ (unsigned)(qa[1] + qb[1]) * 19349663U ^ (unsigned)(qa[2] + qb[2]) * 83492791U);
    }

    for (k = 0, u = 0.0f; k < n; k++) {
        int m = ((k + 1 < n) ? sg[k + 1].base : total - 1) - sg[k].base;
        int last = (k == n - 1) ? m : m - 1;
        vec3_t va[2][2], vn[2][2];

        for (s = 0; s < 2; s++) {
            EC_RimVertexDir(sg, n, k, s, qfalse, va[0][s]);
            EC_RimVertexDir(sg, n, k + 1, s, qfalse, va[1][s]);
            EC_RimVertexDir(sg, n, k, s, qtrue, vn[0][s]);
            EC_RimVertexDir(sg, n, k + 1, s, qtrue, vn[1][s]);
            if (oset[k][s])
                VectorCopy(odir[k][s], va[0][s]);
            if (oset[k + 1][s])
                VectorCopy(odir[k + 1][s], va[1][s]);
        }
        for (j = 0; j <= last; j++) {
            ecRimSample_t* x = &sm[sg[k].base + j];
            float f = (float)j / (float)m;
            float chip = 0.0f, chipSide[2] = {1.0f, 1.0f};
            int c, c0;

            Com_Memset(x, 0, sizeof(*x));
            x->seg = k;
            x->u = u + f * sg[k].len;
            for (s = 0; s < 3; s++)
                x->p[s] = ecr.wpos[V[k]][s] + f * (ecr.wpos[V[k + 1]][s] - ecr.wpos[V[k]][s]);
            for (s = 0; s < 2; s++) {
                int a;
                for (a = 0; a < 3; a++) {
                    x->in[s][a] = va[0][s][a] + f * (va[1][s][a] - va[0][s][a]);
                    x->n[s][a] = vn[0][s][a] + f * (vn[1][s][a] - vn[0][s][a]);
                }
                VectorNormalize(x->in[s]);
                VectorNormalize(x->n[s]);
            }
            VectorAdd(x->n[0], x->n[1], x->bis);
            VectorNormalize(x->bis);
            x->ki = (int)floor(x->u / step + 0.5f);

            c0 = (int)floor(x->u / cell);
            for (c = c0 - 1; c <= c0 + 1; c++) {
                float center, halfw, depth, w;

                if (EC_Rand(seed + 99, c) >= chipChance)
                    continue;
                center = ((float)c + 0.2f + 0.6f * EC_Rand(seed + 101, c)) * cell;
                halfw = 3.0f + 6.0f * EC_Rand(seed + 103, c);
                depth = 2.5f + 4.0f * EC_Rand(seed + 107, c);
                w = fabs(x->u - center) / halfw;
                if (w >= 1.0f)
                    continue;
                depth *= (1.0f - w * w) * (0.75f + 0.5f * EC_Rand(seed + 109, x->ki));
                if (depth > chip) {
                    chip = depth;
                    chipSide[0] = 0.45f + 0.8f * EC_Rand(seed + 113, c);
                    chipSide[1] = 0.45f + 0.8f * EC_Rand(seed + 127, c);
                }
            }
            x->chip = chip;
            for (s = 0; s < 2; s++) {
                float base = 0.9f + 2.6f * EC_Noise(seed + 11 * s + 1, x->u / 9.0f) + 0.8f * (EC_Rand(seed + 17 * s + 3, x->ki) - 0.5f);
                float dmax = sg[k].h[s];

                // never past the middle of the triangles it moves in
                if (k > 0)
                    dmax = MIN(dmax, sg[k - 1].h[s]);
                if (k + 1 < n)
                    dmax = MIN(dmax, sg[k + 1].h[s]);
                x->d[s] = MIN((MAX(base, 0.6f) + chip * chipSide[s]) * ec.depthScale, MAX(0.45f * dmax, 0.0f));
                if (j == 0 && oset[k][s])
                    x->d[s] = MIN(x->d[s], ocap[k][s]);
            }
        }
        u += sg[k].len;
    }

    free(odir);
    free(ocap);
    free(oset);

    // closed at both ends and wherever something else touches the crease, and tapering towards there
    EC_RimTouch(sg, n, sm, total, held);
    for (j = 0; j < total; j++)
        numHeld += held[j];
    held[0] = held[total - 1] = 1;
    // but open where it goes on from a stretch: the stretch's own faces touch it there
    for (k = 0; k < 2; k++) {
        if (!joint[k])
            continue;
        for (j = 0; j < total; j++) {
            if (fabs(sm[j].u - (k ? len : 0.0f)) < 1.0f)
                held[j] = 0;
        }
    }
    {
        float lastHeld = -1e9f;
        for (j = 0; j < total; j++) {
            if (held[j])
                lastHeld = sm[j].u;
            dist[j] = sm[j].u - lastHeld;
        }
        lastHeld = 1e9f;
        for (j = total - 1; j >= 0; j--) {
            if (held[j])
                lastHeld = sm[j].u;
            dist[j] = MIN(dist[j], lastHeld - sm[j].u);
        }
    }
    for (j = 0; j < total; j++) {
        float taper = EC_Smooth(dist[j] / EC_TAPER);

        sm[j].chip *= taper;
        for (s = 0; s < 2; s++) {
            sm[j].d[s] *= taper;
            vmax = MAX(vmax, sm[j].d[s]);
            VectorMA(sm[j].p, sm[j].d[s], sm[j].in[s], sm[j].pos[s]);
        }
    }
    free(held);
    free(dist);

    // the end that goes on from a stretch: the stretch's own cut, point for point
    for (k = 0; k < 2; k++) {
        const ecRimJoint_t* J = joint[k];
        const ecEdge_t* A;
        ecRimSample_t* x;
        int si, numRows = (ec.level >= 2) ? 4 : 3, r;
        vec3_t at;

        if (!J)
            continue;
        A = &ec.edges[J->edge];
        si = A->firstSample + (J->which ? A->numSamples - 1 : 0);
        x = &sm[k ? total - 1 : 0];
        VectorMA(A->org, J->which ? A->ub : A->ua, A->dir, at);
        VectorCopy(at, x->p);
        VectorCopy(A->bis, x->bis);
        for (s = 0; s < 2; s++) {
            VectorCopy(A->t[J->face[s]], x->in[s]);
            x->d[s] = ec.sd[J->face[s]][si];
            vmax = MAX(vmax, x->d[s]);
            VectorMA(at, x->d[s], x->in[s], x->pos[s]);
        }
        x->fixed = 1;
        // as EC_BuildStrip sinks its rows between, counted from the stretch's first face
        for (r = 1; r < numRows - 1; r++) {
            int rb = (J->face[0] == 0) ? r : numRows - 1 - r;
            float f = (float)rb / (float)(numRows - 1);
            float sink = (rb == 1) ? ec.sr[si] : ec.sr2[si];
            vec3_t base;

            if (numRows > 3)
                sink *= 0.8f;
            VectorScale(A->t[0], (1.0f - f) * ec.sd[0][si], base);
            VectorMA(base, f * ec.sd[1][si], A->t[1], base);
            for (s = 0; s < 2; s++) {
                float toward = -DotProduct(A->bis, A->t[s]);
                if (toward > 0.01f)
                    sink = MIN(sink, MAX(0.0f, 0.9f * (ec.sd[s][si] - DotProduct(base, A->t[s])) / toward));
            }
            VectorAdd(at, base, x->mid[r - 1]);
            VectorMA(x->mid[r - 1], -sink, A->bis, x->mid[r - 1]);
            x->midDepth[r - 1] = sink / MAX(MAX(ec.sd[0][si], ec.sd[1][si]), 0.5f);
        }
        {
            ecRimLid_t* L;

            EC_GROW(ecr.lids, ecr.numLids, ecr.maxLids, 1);
            L = &ecr.lids[ecr.numLids++];
            VectorCopy(at, L->pts[0]);
            VectorCopy(x->pos[0], L->pts[1]);
            L->n = 2;
            for (r = 1; r < numRows - 1; r++) {
                VectorCopy(x->mid[r - 1], L->pts[L->n]);
                L->n++;
            }
            VectorCopy(x->pos[1], L->pts[L->n]);
            L->n++;
            VectorCopy(A->dir, L->dir);
        }
        ecr.numJoined++;
    }
    if (vmax < 0.3f && !joint[0] && !joint[1])
        return;

    EC_GROW(ecr.rims, ecr.numRims, ecr.maxRims, 1);
    rim = &ecr.rims[ecr.numRims];
    rim->firstSeg = firstSeg;
    rim->numSegs = n;
    rim->firstSample = firstSample;
    rim->numSamples = total;
    rim->seed = seed;
    for (k = 0; k < n; k++) {
        ecr.edges[E[k]].rim = ecr.numRims;
        ecr.edges[E[k]].seg = k;
        if (k > 0) {
            ecr.vRim[V[k]] = ecr.numRims;
            ecr.vSample[V[k]] = firstSample + sg[k].base;
            ecr.vSeg[V[k]] = firstSeg + k;
        }
    }
    ecr.vEnd[V[0]] = ecr.vEnd[V[n]] = 1;
    // a joined end moves with the stretch's cut, as the vertexes along the crease do
    for (k = 0; k < 2; k++) {
        if (joint[k]) {
            int v = V[k ? n : 0];
            ecr.vEnd[v] = 0;
            ecr.vRim[v] = ecr.numRims;
            ecr.vSample[v] = firstSample + (k ? total - 1 : 0);
            ecr.vSeg[v] = firstSeg + (k ? n : 0);
        }
    }
    ecr.numRims++;
    ecr.numSegs += n;
    ecr.numSamples += total;
    ecr.numHeld += numHeld;
    ecr.length += len;
    if (r_edgeChipDebug->integer & 1)
        ri.Printf(PRINT_ALL, "edgechip: curved rim (%.1f %.1f %.1f) - (%.1f %.1f %.1f), %.0f units, %d pieces, surfaces %d %d to %d %d, normals (%.2f %.2f %.2f) (%.2f %.2f %.2f), deepest %.2f, %d samples touched\n",
                  ecr.wpos[V[0]][0], ecr.wpos[V[0]][1], ecr.wpos[V[0]][2], ecr.wpos[V[n]][0], ecr.wpos[V[n]][1], ecr.wpos[V[n]][2], len, n, sg[0].surf[0], sg[0].surf[1], sg[n - 1].surf[0], sg[n - 1].surf[1], sg[0].n[0][0], sg[0].n[0][1],
                  sg[0].n[0][2], sg[0].n[1][0], sg[0].n[1][1], sg[0].n[1][2], vmax, numHeld);
}

// a curve's triangles again, its vertexes on a crease moved back and the triangles on it fanned along the profile
static void EC_RimFaces(int s) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
    ecBuild_t* b = &ec.builds[s];
    int i, k;

    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        int w[3], idx[3], rimEdge = -1, rk = 0;
        qboolean moved[3];
        vec3_t q[3];

        for (k = 0; k < 3; k++) {
            int r;
            w[k] = ecr.widx[s][cv->indexes[i + k]];
            r = ecr.vRim[w[k]];
            moved[k] = qfalse;
            VectorCopy(cv->verts[cv->indexes[i + k]].xyz, q[k]);
            if (ecr.vEnd[w[k]])
                VectorCopy(ecr.wpos[w[k]], q[k]);
            if (r >= 0) {
                const ecRim_t* rm = &ecr.rims[r];
                int kv = ecr.vSeg[w[k]] - rm->firstSeg, side = -1, q2, sd2;

                // the piece that ends at the vertex and the one that starts there
                for (sd2 = 0; sd2 < 2 && side < 0; sd2++) {
                    for (q2 = kv - 1; q2 <= kv; q2++) {
                        if (q2 >= 0 && q2 < rm->numSegs && ecr.segs[rm->firstSeg + q2].surf[sd2] == s)
                            side = sd2;
                    }
                }

                if (side >= 0) {
                    VectorCopy(ecr.samples[ecr.vSample[w[k]]].pos[side], q[k]);
                    moved[k] = qtrue;
                }
            }
        }
        if (w[0] == w[1] || w[1] == w[2] || w[0] == w[2])
            continue;
        for (k = 0; k < 3; k++) {
            ecVert_t v;
            vec3_t n;

            if (moved[k]) {
                EC_RimAttr(s, i, q[k], &v, n);
            } else {
                EC_UnpackVert(&cv->verts[cv->indexes[i + k]], &v);
                VectorCopy(q[k], v.xyz);
                R_VaoUnpackNormal(n, (int16_t*)cv->verts[cv->indexes[i + k]].normal);
            }
            idx[k] = EC_BuildVert(b, &v, n, 1.0f);
        }
        for (k = 0; k < 3 && rimEdge < 0; k++) {
            int e = EC_RimEdgeFind(w[k], w[(k + 1) % 3]);
            if (e >= 0 && ecr.edges[e].rim >= 0) {
                rimEdge = e;
                rk = k;
            }
        }
        if (rimEdge < 0) {
            EC_BuildTri(b, idx[0], idx[1], idx[2]);
            continue;
        }
        {
            const ecRim_t* rim = &ecr.rims[ecr.edges[rimEdge].rim];
            const ecRimSeg_t* sg = &ecr.segs[rim->firstSeg + ecr.edges[rimEdge].seg];
            const ecRimSample_t* sm = &ecr.samples[rim->firstSample];
            int side = (sg->surf[0] == s) ? 0 : 1;
            int seg = ecr.edges[rimEdge].seg;
            int first = sg->base, lastS = (seg + 1 < rim->numSegs) ? sg[1].base : rim->numSamples - 1;
            int m = lastS - first, j, prev, apex = idx[(rk + 2) % 3];
            qboolean forward = (sg->v[0] == w[rk]);

            // from the triangle's own two vertexes inwards: the ends weld with its neighbours
            prev = idx[rk];
            for (j = 1; j <= m; j++) {
                int cur;

                if (j == m) {
                    cur = idx[(rk + 1) % 3];
                } else {
                    ecVert_t v;
                    vec3_t n;
                    EC_RimAttr(s, i, sm[forward ? first + j : lastS - j].pos[side], &v, n);
                    cur = EC_BuildVert(b, &v, n, 1.0f);
                }
                EC_BuildTri(b, apex, prev, cur);
                prev = cur;
            }
        }
    }
}

// the chamfer between the two cut lines of a crease
static void EC_RimStrip(const ecRim_t* rim) {
    int numRows = (ec.level >= 2) ? 4 : 3;
    int n = rim->numSamples, r, j, s, k;
    const ecRimSample_t* sm = &ecr.samples[rim->firstSample];
    const ecRimSeg_t* sg = &ecr.segs[rim->firstSeg];
    ecRimPt_t* pts = malloc(sizeof(*pts) * numRows * n);
    double acc = 0.0;
    float sign;

    for (r = 0; r < numRows; r++) {
        float f = (float)r / (float)(numRows - 1);

        for (j = 0; j < n; j++) {
            ecRimPt_t* pt = &pts[r * n + j];
            const ecRimSample_t* x = &sm[j];

            VectorClear(pt->normal);
            pt->idx[0] = pt->idx[1] = -1;
            pt->idxSurf[0] = pt->idxSurf[1] = -1;
            pt->depth = 0.0f;
            if (r == 0 || r == numRows - 1) {
                VectorCopy(x->pos[r ? 1 : 0], pt->xyz);
            } else if (x->fixed) {
                VectorCopy(x->mid[r - 1], pt->xyz);
                pt->depth = x->midDepth[r - 1];
            } else {
                float sink = (0.1f + 0.4f * EC_Rand(rim->seed + (r == 1 ? 131 : 137), x->ki)) * MIN(x->d[0], x->d[1]) + 0.25f * x->chip * ec.depthScale;
                vec3_t base;

                if (numRows > 3)
                    sink *= 0.8f;
                VectorScale(x->in[0], (1.0f - f) * x->d[0], base);
                VectorMA(base, f * x->d[1], x->in[1], base);
                // never under a surface past its cut line
                for (s = 0; s < 2; s++) {
                    float toward = -DotProduct(x->bis, x->in[s]);
                    if (toward > 0.01f)
                        sink = MIN(sink, MAX(0.0f, 0.9f * (x->d[s] - DotProduct(base, x->in[s])) / toward));
                }
                VectorAdd(x->p, base, pt->xyz);
                VectorMA(pt->xyz, -sink, x->bis, pt->xyz);
                pt->depth = sink / MAX(MAX(x->d[0], x->d[1]), 0.5f);
            }
        }
    }

    // which way the strip's triangles face, decided once: a sliver's own normal points anywhere
    for (r = 0; r + 1 < numRows; r++) {
        for (j = 0; j + 1 < n; j++) {
            vec3_t e1, e2, c;
            VectorSubtract(pts[(r + 1) * n + j].xyz, pts[r * n + j].xyz, e1);
            VectorSubtract(pts[r * n + j + 1].xyz, pts[r * n + j].xyz, e2);
            CrossProduct(e1, e2, c);
            acc += DotProduct(c, sm[j].bis);
        }
    }
    sign = (acc >= 0.0) ? 1.0f : -1.0f;

    for (r = 0; r + 1 < numRows; r++) {
        for (j = 0; j + 1 < n; j++) {
            int t[2][3];
            t[0][0] = r * n + j;
            t[0][1] = (r + 1) * n + j;
            t[0][2] = r * n + j + 1;
            t[1][0] = r * n + j + 1;
            t[1][1] = (r + 1) * n + j;
            t[1][2] = (r + 1) * n + j + 1;
            for (k = 0; k < 2; k++) {
                vec3_t e1, e2, c;
                VectorSubtract(pts[t[k][1]].xyz, pts[t[k][0]].xyz, e1);
                VectorSubtract(pts[t[k][2]].xyz, pts[t[k][0]].xyz, e2);
                CrossProduct(e1, e2, c);
                for (s = 0; s < 3; s++)
                    VectorMA(pts[t[k][s]].normal, sign, c, pts[t[k][s]].normal);
            }
        }
    }
    for (r = 0; r < numRows; r++) {
        for (j = 0; j < n; j++) {
            if (VectorNormalize(pts[r * n + j].normal) < 1e-8f)
                VectorCopy(sm[j].bis, pts[r * n + j].normal);
        }
    }

    // each half of the chamfer goes to the curve of its side
    for (r = 0; r + 1 < numRows; r++) {
        int side = (r < numRows / 2) ? 0 : 1;

        for (j = 0; j + 1 < n; j++) {
            const ecRimSeg_t* g = &sg[sm[j].seg];
            int surfNum = g->surf[side];
            ecBuild_t* b = &ec.builds[surfNum];
            int t[2][3];
            t[0][0] = r * n + j;
            t[0][1] = (r + 1) * n + j;
            t[0][2] = r * n + j + 1;
            t[1][0] = r * n + j + 1;
            t[1][1] = (r + 1) * n + j;
            t[1][2] = (r + 1) * n + j + 1;
            for (k = 0; k < 2; k++) {
                int idx[3];

                if (EC_TriArea2(pts[t[k][0]].xyz, pts[t[k][1]].xyz, pts[t[k][2]].xyz) <= 1e-8f)
                    continue;
                for (s = 0; s < 3; s++) {
                    ecRimPt_t* pt = &pts[t[k][s]];

                    if (pt->idxSurf[side] != surfNum) {
                        ecVert_t v;
                        vec3_t L, unused;
                        float lamC, lamF, shade;

                        EC_RimAttr(surfNum, g->tri[side], pt->xyz, &v, unused);
                        VectorCopy(g->n[side], L);
                        R_LightDirForPoint(pt->xyz, L, (float*)g->n[side], ec.w);
                        lamC = 0.55f + 0.45f * DotProduct(pt->normal, L);
                        lamF = 0.55f + 0.45f * DotProduct(g->n[side], L);
                        shade = lamC / MAX(lamF, 0.1f);
                        shade *= 0.92f * (1.0f - 0.3f * Com_Clamp(0.0f, 1.0f, pt->depth));
                        shade = Com_Clamp(0.35f, 1.0f, shade);
                        pt->idx[side] = EC_BuildVert(b, &v, pt->normal, shade);
                        pt->idxSurf[side] = surfNum;
                    }
                    idx[s] = pt->idx[side];
                }
                // the map's front faces are clockwise
                if (sign > 0.0f)
                    EC_BuildTri(b, idx[0], idx[2], idx[1]);
                else
                    EC_BuildTri(b, idx[0], idx[1], idx[2]);
                ecr.numTris++;
            }
        }
    }
    free(pts);

    // every curve along the crease is a partner of the others: its chamfers close their cut too
    {
        int surfs[64], numSurfs = 0, a, b2;

        for (k = 0; k < rim->numSegs; k++) {
            for (s = 0; s < 2; s++) {
                for (a = 0; a < numSurfs && surfs[a] != sg[k].surf[s]; a++)
                    ;
                if (a == numSurfs && numSurfs < (int)ARRAY_LEN(surfs))
                    surfs[numSurfs++] = sg[k].surf[s];
            }
        }
        EC_GROW(ec.pairs, ec.numPairs, ec.maxPairs, 2 * numSurfs * numSurfs);
        for (a = 0; a < numSurfs; a++) {
            for (b2 = 0; b2 < numSurfs; b2++) {
                if (a == b2)
                    continue;
                ec.pairs[ec.numPairs++] = surfs[a];
                ec.pairs[ec.numPairs++] = surfs[b2];
            }
        }
    }
}

/*
r_edgeChipDebug 1: are the rebuilt curves as closed as the plain ones?  Every
edge of the new triangles that only one triangle has must be an edge only
one triangle had before (the curve's own border).
*/
typedef struct {
    unsigned key[6];
    int count[2];  // plain, rebuilt
    int used;
} ecRimOpen_t;

static void EC_RimOpenAdd(ecRimOpen_t* tab, int size, const float* a, const float* b, int which) {
    unsigned key[6], h;
    int qa[3], qb[3], i;

    // to 1/64 unit: two curves give the same corner a hair apart
    for (i = 0; i < 3; i++) {
        qa[i] = (int)floor(a[i] * 64.0f + 0.5f);
        qb[i] = (int)floor(b[i] * 64.0f + 0.5f);
    }
    if (!memcmp(qa, qb, sizeof(qa)))
        return;
    if (memcmp(qa, qb, sizeof(qa)) > 0) {
        Com_Memcpy(key, qb, sizeof(qb));
        Com_Memcpy(key + 3, qa, sizeof(qa));
    } else {
        Com_Memcpy(key, qa, sizeof(qa));
        Com_Memcpy(key + 3, qb, sizeof(qb));
    }
    for (i = 0, h = 0; i < 6; i++)
        h = EC_Hash(h ^ key[i]);
    for (h &= size - 1; tab[h].used; h = (h + 1) & (size - 1)) {
        if (!memcmp(tab[h].key, key, sizeof(key)))
            break;
    }
    if (!tab[h].used) {
        tab[h].used = 1;
        Com_Memcpy(tab[h].key, key, sizeof(key));
    }
    tab[h].count[which]++;
}

static int EC_RimAudit(const byte* used) {
    int s, i, k, numEdges = 0, size = 1024, open = 0;
    ecRimOpen_t* tab;

    for (s = 0; s < ec.w->numsurfaces; s++) {
        if (used[s])
            numEdges += ((const srfBspSurface_t*)ec.w->surfaces[s].data)->numIndexes + ec.builds[s].numIndexes;
    }
    while (size < numEdges * 2)
        size *= 2;
    tab = calloc(size, sizeof(*tab));
    for (s = 0; s < ec.w->numsurfaces; s++) {
        const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
        const ecBuild_t* b = &ec.builds[s];

        if (!used[s])
            continue;
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            if (EC_TriArea2(cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz) <= 0.0f)
                continue;
            for (k = 0; k < 3; k++)
                EC_RimOpenAdd(tab, size, cv->verts[cv->indexes[i + k]].xyz, cv->verts[cv->indexes[i + (k + 1) % 3]].xyz, 0);
        }
        for (i = 0; i + 2 < b->numIndexes; i += 3) {
            if (EC_TriArea2(b->verts[b->indexes[i]].xyz, b->verts[b->indexes[i + 1]].xyz, b->verts[b->indexes[i + 2]].xyz) <= 0.0f)
                continue;
            for (k = 0; k < 3; k++)
                EC_RimOpenAdd(tab, size, b->verts[b->indexes[i + k]].xyz, b->verts[b->indexes[i + (k + 1) % 3]].xyz, 1);
        }
    }
    /*
    The edges only one triangle has, before and after.  A new one is no
    opening if it runs along a border the plain curves had, or along other
    new ones: two curves need not have the same vertexes along their border
    (and give the same corner a few hundredths apart), so the edges of one
    side lie on those of the other without being the same.
    */
    {
        float (*odd[2])[6];
        int numOdd[2] = {0, 0}, w, a, c;

        for (w = 0; w < 2; w++) {
            for (i = 0; i < size; i++)
                numOdd[w] += tab[i].used && (tab[i].count[w] & 1);
            odd[w] = malloc(sizeof(**odd) * (numOdd[w] + 1));
            numOdd[w] = 0;
            for (i = 0; i < size; i++) {
                if (tab[i].used && (tab[i].count[w] & 1)) {
                    const int* f = (const int*)tab[i].key;
                    for (k = 0; k < 6; k++)
                        odd[w][numOdd[w]][k] = f[k] / 64.0f;
                    numOdd[w]++;
                }
            }
        }
        for (a = 0; a < numOdd[1]; a++) {
            const float* e = odd[1][a];
            qboolean covered = qtrue;

            for (c = 0; c <= 4 && covered; c++) {
                vec3_t p;
                qboolean found = qfalse;

                for (k = 0; k < 3; k++)
                    p[k] = e[k] + (e[3 + k] - e[k]) * (0.1f + 0.2f * c);
                for (w = 0; w < 2 && !found; w++) {
                    for (i = 0; i < numOdd[w] && !found; i++) {
                        const float* o = odd[w][i];
                        vec3_t ab, ap, q;
                        float len2, t;

                        if (w == 1 && i == a)
                            continue;
                        VectorSubtract(o + 3, o, ab);
                        VectorSubtract(p, o, ap);
                        len2 = DotProduct(ab, ab);
                        t = (len2 > 0.0f) ? Com_Clamp(0.0f, 1.0f, DotProduct(ap, ab) / len2) : 0.0f;
                        VectorMA(o, t, ab, q);
                        found = DistanceSquared(p, q) < 0.08f * 0.08f;
                    }
                }
                covered = found;
            }
            // the end of a crease that goes on from a stretch is open towards the stretch's own notch
            if (!covered) {
                int ends = 0;
                for (c = 0; c < 2; c++) {
                    qboolean at = qfalse;
                    for (i = 0; i < ecr.numLids && !at; i++) {
                        for (k = 0; k < ecr.lids[i].n && !at; k++)
                            at = DistanceSquared(e + 3 * c, ecr.lids[i].pts[k]) < 0.05f * 0.05f;
                    }
                    ends += at;
                }
                covered = (ends == 2);
            }
            if (!covered) {
                if (open < 8)
                    ri.Printf(PRINT_ALL, "edgechip: curved rim open edge (%.2f %.2f %.2f) - (%.2f %.2f %.2f)\n", e[0], e[1], e[2], e[3], e[4], e[5]);
                open++;
            }
        }
        free(odd[0]);
        free(odd[1]);
    }
    free(tab);
    return open;
}

static void ECK_AddSeg(const vec3_t a, const vec3_t b, float reach);

#define EC_LID_PTS 16

// a convex polygon by a line of its plane: what lies on the side of pn, and the rest
static void EC_LidSplit(vec3_t* in, int n, const vec3_t a, const vec3_t pn, vec3_t* inside, int* numIn, vec3_t* outside, int* numOut) {
    int i, k;

    *numIn = *numOut = 0;
    for (i = 0; i < n; i++) {
        const float* p = in[i];
        const float* q = in[(i + 1) % n];
        vec3_t d;
        float dp, dq;

        VectorSubtract(p, a, d);
        dp = DotProduct(d, pn);
        VectorSubtract(q, a, d);
        dq = DotProduct(d, pn);
        if (dp >= 0.0f && *numIn < EC_LID_PTS) {
            VectorCopy(p, inside[*numIn]);
            (*numIn)++;
        }
        if (dp <= 0.0f && *numOut < EC_LID_PTS) {
            VectorCopy(p, outside[*numOut]);
            (*numOut)++;
        }
        if ((dp > 0.0f && dq < 0.0f) || (dp < 0.0f && dq > 0.0f)) {
            vec3_t x;
            float f = dp / (dp - dq);
            for (k = 0; k < 3; k++)
                x[k] = p[k] + f * (q[k] - p[k]);
            if (*numIn < EC_LID_PTS) {
                VectorCopy(x, inside[*numIn]);
                (*numIn)++;
            }
            if (*numOut < EC_LID_PTS) {
                VectorCopy(x, outside[*numOut]);
                (*numOut)++;
            }
        }
    }
}

static float EC_LidArea(vec3_t* p, int n) {
    float area = 0.0f;
    int i;

    for (i = 1; i + 1 < n; i++)
        area += sqrt(EC_TriArea2(p[0], p[i], p[i + 1]));
    return area;
}

// a triangle without the notch's section: its pieces (each convex, wound as the triangle); 0: the section does not reach it
static int EC_LidCut(const ecRimLid_t* L, const vec3_t normal, const float* t0, const float* t1, const float* t2, vec3_t pieces[][EC_LID_PTS], int* pieceN, int maxPieces) {
    vec3_t cur[EC_LID_PTS], in[EC_LID_PTS], out[EC_LID_PTS], centre;
    int n = 3, numPieces = 0, i, k, numIn, numOut;

    VectorCopy(t0, cur[0]);
    VectorCopy(t1, cur[1]);
    VectorCopy(t2, cur[2]);
    VectorClear(centre);
    for (i = 0; i < L->n; i++)
        VectorMA(centre, 1.0f / (float)L->n, L->pts[i], centre);
    for (i = 0; i < L->n && n >= 3; i++) {
        const float* a = L->pts[i];
        const float* b = L->pts[(i + 1) % L->n];
        vec3_t e, pn, d;

        VectorSubtract(b, a, e);
        CrossProduct(normal, e, pn);
        if (VectorNormalize(pn) < 1e-6f)
            continue;
        VectorSubtract(centre, a, d);
        if (DotProduct(d, pn) < 0.0f)
            VectorScale(pn, -1.0f, pn);
        EC_LidSplit(cur, n, a, pn, in, &numIn, out, &numOut);
        if (numOut >= 3 && EC_LidArea(out, numOut) > 1e-4f && numPieces < maxPieces) {
            for (k = 0; k < numOut; k++)
                VectorCopy(out[k], pieces[numPieces][k]);
            pieceN[numPieces++] = numOut;
        }
        n = numIn;
        for (k = 0; k < n; k++)
            VectorCopy(in[k], cur[k]);
    }
    if (n < 3 || EC_LidArea(cur, n) < 0.005f)
        return 0;
    return numPieces ? numPieces : -1;  // -1: all of it inside the section
}

// a point of a built triangle as a vertex of its own: all of it from the triangle's three
static int EC_LidVert(ecBuild_t* b, const int* tri, const vec3_t p) {
    ecVert_t v[3], ab, out;
    vec3_t n, e0, e1, e2, c;
    float w[3], sum, shade = b->shade[tri[0]];
    int k;

    for (k = 0; k < 3; k++)
        EC_UnpackVert(&b->verts[tri[k]], &v[k]);
    R_VaoUnpackNormal(n, (int16_t*)b->verts[tri[0]].normal);
    VectorSubtract(v[0].xyz, p, e0);
    VectorSubtract(v[1].xyz, p, e1);
    VectorSubtract(v[2].xyz, p, e2);
    CrossProduct(e1, e2, c);
    w[0] = VectorLength(c);
    CrossProduct(e2, e0, c);
    w[1] = VectorLength(c);
    CrossProduct(e0, e1, c);
    w[2] = VectorLength(c);
    sum = w[0] + w[1] + w[2];
    if (sum < 1e-12f)
        return tri[0];
    EC_LerpVert(&v[0], &v[1], (w[0] + w[1] > 1e-12f) ? w[1] / (w[0] + w[1]) : 0.0f, &ab);
    EC_LerpVert(&ab, &v[2], w[2] / sum, &out);
    VectorCopy(p, out.xyz);
    return EC_BuildVert(b, &out, n, shade);
}

/*
The block's end face lies across the edge where its stretch goes on in a
crease: hidden by the curves until the notch opens beside it, where its
corner would stand in the notch like a fin.  The faces in that plane lose
the notch's section, and so does what lies a quarter of a unit behind it:
the face's sunk copy and the end of the block's inner hull.
*/
static void EC_RimLids(void) {
    static vec3_t pieces[8][EC_LID_PTS];
    int pieceN[8];
    int l, s, i, k, p, c;

    for (l = 0; l < ecr.numLids; l++) {
        const ecRimLid_t* L = &ecr.lids[l];

        for (s = 0; s < ec.w->numsurfaces; s++) {
            const msurface_t* surf = &ec.w->surfaces[s];
            const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
            ecBuild_t* b = &ec.builds[s];
            const float* N;
            qboolean fresh;
            int numFace, num;

            if (!ec.surfOk[s])
                continue;
            N = cv->cullPlane.normal;
            if (fabs(DotProduct(N, L->dir)) < 0.999f || fabs(DotProduct(N, L->pts[0]) - cv->cullPlane.dist) > 0.05f)
                continue;
            for (k = 0; k < 3; k++) {
                if (L->pts[0][k] < surf->cullinfo.bounds[0][k] - 1.0f || L->pts[0][k] > surf->cullinfo.bounds[1][k] + 1.0f)
                    break;
            }
            if (k < 3)
                continue;

            fresh = !b->numIndexes && !b->numSafe[0] && !b->numSafe[1];
            // does the section reach it at all?
            if (fresh) {
                for (i = 0; i + 2 < cv->numIndexes; i += 3) {
                    if (EC_LidCut(L, N, cv->verts[cv->indexes[i]].xyz, cv->verts[cv->indexes[i + 1]].xyz, cv->verts[cv->indexes[i + 2]].xyz, pieces, pieceN, 8))
                        break;
                }
                if (i + 2 >= cv->numIndexes)
                    continue;
            }
            numFace = fresh ? cv->numIndexes : b->numFaceIndexes;
            for (i = 0; i + 2 < numFace; i += 3) {
                const float* t[3];
                int idx[3];

                for (k = 0; k < 3; k++)
                    t[k] = fresh ? cv->verts[cv->indexes[i + k]].xyz : b->verts[b->indexes[i + k]].xyz;
                num = EC_LidCut(L, N, t[0], t[1], t[2], pieces, pieceN, 8);
                if (!num) {
                    if (fresh) {
                        for (k = 0; k < 3; k++) {
                            ecVert_t v;
                            vec3_t n;
                            EC_UnpackVert(&cv->verts[cv->indexes[i + k]], &v);
                            R_VaoUnpackNormal(n, (int16_t*)cv->verts[cv->indexes[i + k]].normal);
                            idx[k] = EC_BuildVert(b, &v, n, 1.0f);
                        }
                        EC_BuildTri(b, idx[0], idx[1], idx[2]);
                    }
                    continue;
                }
                if (!fresh)
                    b->indexes[i + 1] = b->indexes[i + 2] = b->indexes[i];  // gone; its pieces follow
                for (p = 0; p < num; p++) {
                    int first = -1, prev = -1;
                    for (c = 0; c < pieceN[p]; c++) {
                        ecVert_t v;
                        int cur;
                        EC_SampleSurface(s, pieces[p][c], &v);
                        VectorCopy(pieces[p][c], v.xyz);
                        cur = EC_BuildVert(b, &v, N, 1.0f);
                        if (c == 0) {
                            first = cur;
                        } else if (c >= 2 && first != prev && prev != cur && first != cur) {
                            if (fresh) {
                                EC_BuildTri(b, first, prev, cur);
                            } else {
                                // (the chamfers follow the faces in b->indexes: kept apart, drawn as face)
                                EC_GROW(b->lid, b->numLid, b->maxLid, 3);
                                b->lid[b->numLid++] = first;
                                b->lid[b->numLid++] = prev;
                                b->lid[b->numLid++] = cur;
                            }
                        }
                        prev = cur;
                    }
                }
            }
            if (fresh)
                b->numFaceIndexes = b->numIndexes;
            ecr.numLidFaces++;
        }

        // what lies just behind it: the face's sunk copy, the end of the block's inner hull
        for (s = 0; s < ec.w->numsurfaces; s++) {
            const msurface_t* surf = &ec.w->surfaces[s];
            ecBuild_t* b = &ec.builds[s];
            int list;

            if (!b->numSafe[0] && !b->numSafe[1])
                continue;
            for (k = 0; k < 3; k++) {
                if (L->pts[0][k] < surf->cullinfo.bounds[0][k] - 1.0f || L->pts[0][k] > surf->cullinfo.bounds[1][k] + 1.0f)
                    break;
            }
            if (k < 3)
                continue;
            for (list = 0; list < 2; list++) {
                int end = b->numSafe[list];

                for (i = 0; i + 2 < end; i += 3) {
                    int tri[3], num;
                    vec3_t t[3], e1, e2, n, d;
                    float off;

                    for (k = 0; k < 3; k++) {
                        tri[k] = b->safe[list][i + k];
                        VectorCopy(b->verts[tri[k]].xyz, t[k]);
                    }
                    VectorSubtract(t[1], t[0], e1);
                    VectorSubtract(t[2], t[0], e2);
                    CrossProduct(e1, e2, n);
                    if (VectorNormalize(n) < 1e-6f || fabs(DotProduct(n, L->dir)) < 0.999f)
                        continue;
                    VectorSubtract(t[0], L->pts[0], d);
                    off = fabs(DotProduct(d, L->dir));
                    if (off < 0.01f || off > 0.5f)
                        continue;
                    num = EC_LidCut(L, L->dir, t[0], t[1], t[2], pieces, pieceN, 8);
                    if (!num)
                        continue;
                    for (p = 0; p < num; p++) {
                        int first = -1, prev = -1;
                        for (c = 0; c < pieceN[p]; c++) {
                            int cur = EC_LidVert(b, tri, pieces[p][c]);
                            if (c == 0) {
                                first = cur;
                            } else if (c >= 2 && first != prev && prev != cur && first != cur) {
                                EC_GROW(b->safe[list], b->numSafe[list], b->maxSafe[list], 3);
                                b->safe[list][b->numSafe[list]++] = first;
                                b->safe[list][b->numSafe[list]++] = prev;
                                b->safe[list][b->numSafe[list]++] = cur;
                            }
                            prev = cur;
                        }
                    }
                    b->safe[list][i + 1] = b->safe[list][i + 2] = b->safe[list][i];  // gone; its pieces are at the end
                }
            }
        }
    }
}

static void EC_FreeRims(void) {
    int s;

    if (ecr.widx) {
        for (s = 0; s < ecr.numWidx; s++)
            EC_FREE(ecr.widx[s]);
    }
    EC_FREE(ecr.widx);
    EC_FREE(ecr.wq);
    EC_FREE(ecr.wpos);
    EC_FREE(ecr.wnext);
    EC_FREE(ecr.edges);
    EC_FREE(ecr.rims);
    EC_FREE(ecr.segs);
    EC_FREE(ecr.samples);
    EC_FREE(ecr.vRim);
    EC_FREE(ecr.vSample);
    EC_FREE(ecr.vEnd);
    EC_FREE(ecr.vSeg);
    EC_FREE(ecr.vDeg);
    EC_FREE(ecr.chains);
    EC_FREE(ecr.chainV);
    EC_FREE(ecr.chainE);
    EC_FREE(ecr.lids);
    EC_FREE(ec_rimJoints);
    ec_numRimJoints = ec_maxRimJoints = 0;
    Com_Memset(&ecr, 0, sizeof(ecr));
}

static ecRimSeg_t ec_rimTmp[EC_RIM_MAX_CHAIN];

// the creases between curves, found before the stretches: where one starts decides how a stretch ends
static void EC_FindRims(void) {
    int s, i, k, numRim = 0;
    int* adjFirst = NULL;
    int* adjList = NULL;
    byte* brk = NULL;
    static int V[EC_RIM_MAX_CHAIN + 1], E[EC_RIM_MAX_CHAIN];

    EC_FreeRims();
    if (!r_edgeChipCurves->integer)
        return;
    for (i = 0; i < EC_RIM_HASH; i++)
        ecr.whead[i] = ecr.ehead[i] = -1;
    ecr.widx = calloc(ec.w->numsurfaces + 1, sizeof(*ecr.widx));
    ecr.numWidx = ec.w->numsurfaces;

    // the curves' triangles by their edges
    for (s = 0; s < ec.w->numsurfaces; s++) {
        const msurface_t* surf = &ec.w->surfaces[s];
        const srfBspSurface_t* cv = (const srfBspSurface_t*)surf->data;
        qboolean ok = qtrue;

        if (!EC_RimSurfaceOk(surf))
            continue;
        for (i = 0; i < cv->numIndexes; i++)
            ok = ok && cv->indexes[i] < (glIndex_t)cv->numVerts;
        if (!ok)
            continue;
        ecr.widx[s] = malloc(sizeof(int) * cv->numVerts);
        for (i = 0; i < cv->numVerts; i++)
            ecr.widx[s][i] = EC_RimWeld(cv->verts[i].xyz);
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            int w[3];
            vec3_t n;

            for (k = 0; k < 3; k++)
                w[k] = ecr.widx[s][cv->indexes[i + k]];
            if (w[0] == w[1] || w[1] == w[2] || w[0] == w[2] || !EC_RimTriNormal(s, i, n))
                continue;
            for (k = 0; k < 3; k++)
                EC_RimEdgeAdd(w[k], w[(k + 1) % 3], s, i);
        }
    }

    // the sharp convex creases between two curves
    for (i = 0; i < ecr.numEdges; i++) {
        ecRimEdge_t* e = &ecr.edges[i];
        vec3_t n[2], d;
        const float* apex[2];
        float dot;

        if (e->num != 2 || e->surf[0] == e->surf[1])
            continue;
        if (!EC_RimTriNormal(e->surf[0], e->tri[0], n[0]) || !EC_RimTriNormal(e->surf[1], e->tri[1], n[1]))
            continue;
        dot = DotProduct(n[0], n[1]);
        if (dot > 0.8f || dot < -0.95f)
            continue;
        apex[0] = EC_RimApex(e->surf[0], e->tri[0], e->a, e->b);
        apex[1] = EC_RimApex(e->surf[1], e->tri[1], e->a, e->b);
        if (!apex[0] || !apex[1])
            continue;
        VectorSubtract(apex[1], ecr.wpos[e->a], d);
        if (DotProduct(d, n[0]) > -0.01f)
            continue;
        VectorSubtract(apex[0], ecr.wpos[e->a], d);
        if (DotProduct(d, n[1]) > -0.01f)
            continue;
        e->isRim = 1;
    }
    // a triangle with two of them (a corner's tip) keeps both plain: it can only be fanned along one
    for (s = 0; s < ec.w->numsurfaces; s++) {
        const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;

        if (!ecr.widx[s])
            continue;
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            int ed[3], num = 0;
            for (k = 0; k < 3; k++) {
                ed[k] = EC_RimEdgeFind(ecr.widx[s][cv->indexes[i + k]], ecr.widx[s][cv->indexes[i + (k + 1) % 3]]);
                if (ed[k] >= 0 && ecr.edges[ed[k]].isRim)
                    num++;
            }
            if (num < 2)
                continue;
            for (k = 0; k < 3; k++) {
                if (ed[k] >= 0 && ecr.edges[ed[k]].isRim)
                    ecr.edges[ed[k]].isRim = 2;
            }
        }
    }
    for (i = 0; i < ecr.numEdges; i++) {
        if (ecr.edges[i].isRim == 2)
            ecr.edges[i].isRim = 0;
        numRim += ecr.edges[i].isRim;
    }

    if (numRim) {
        // the creases at each vertex; a crease ends where it forks, turns sharply or goes on between other curves
        adjFirst = calloc(ecr.numW + 2, sizeof(int));
        adjList = malloc(sizeof(int) * 2 * numRim);
        brk = calloc(ecr.numW + 1, 1);
        ecr.vRim = malloc(sizeof(int) * (ecr.numW + 1));
        ecr.vSample = malloc(sizeof(int) * (ecr.numW + 1));
        ecr.vEnd = calloc(ecr.numW + 1, 1);
        ecr.vSeg = calloc(ecr.numW + 1, sizeof(int));
        ecr.vDeg = calloc(ecr.numW + 1, 1);
        for (i = 0; i < ecr.numW; i++)
            ecr.vRim[i] = ecr.vSample[i] = -1;
        for (i = 0; i < ecr.numEdges; i++) {
            if (ecr.edges[i].isRim) {
                adjFirst[ecr.edges[i].a + 2]++;
                adjFirst[ecr.edges[i].b + 2]++;
            }
        }
        for (i = 2; i < ecr.numW + 2; i++)
            adjFirst[i] += adjFirst[i - 1];
        for (i = 0; i < ecr.numEdges; i++) {
            if (ecr.edges[i].isRim) {
                adjList[adjFirst[ecr.edges[i].a + 1]++] = i;
                adjList[adjFirst[ecr.edges[i].b + 1]++] = i;
            }
        }
        // adjFirst[v] .. adjFirst[v + 1]: the creases of vertex v
        for (i = 0; i < ecr.numW; i++) {
            int deg = adjFirst[i + 1] - adjFirst[i];

            ecr.vDeg[i] = MIN(deg, 2);
            if (deg != 2) {
                brk[i] = 1;
            } else {
                const ecRimEdge_t* a = &ecr.edges[adjList[adjFirst[i]]];
                const ecRimEdge_t* b = &ecr.edges[adjList[adjFirst[i] + 1]];
                int oa = (a->a == i) ? a->b : a->a, ob = (b->a == i) ? b->b : b->a;
                vec3_t da, db;

                VectorSubtract(ecr.wpos[i], ecr.wpos[oa], da);
                VectorSubtract(ecr.wpos[ob], ecr.wpos[i], db);
                VectorNormalize(da);
                VectorNormalize(db);
                if (DotProduct(da, db) < 0.766f) {
                    brk[i] = 1;
                } else if (MIN(a->surf[0], a->surf[1]) != MIN(b->surf[0], b->surf[1]) || MAX(a->surf[0], a->surf[1]) != MAX(b->surf[0], b->surf[1])) {
                    // between other curves from here: the same crease only if both sides keep facing the same way
                    vec3_t na[2], nb[2];
                    float same, swapped;

                    EC_RimTriNormal(a->surf[0], a->tri[0], na[0]);
                    EC_RimTriNormal(a->surf[1], a->tri[1], na[1]);
                    EC_RimTriNormal(b->surf[0], b->tri[0], nb[0]);
                    EC_RimTriNormal(b->surf[1], b->tri[1], nb[1]);
                    same = MIN(DotProduct(na[0], nb[0]), DotProduct(na[1], nb[1]));
                    swapped = MIN(DotProduct(na[0], nb[1]), DotProduct(na[1], nb[0]));
                    if (MAX(same, swapped) < 0.85f)
                        brk[i] = 1;
                }
            }
        }

        // walk them: from every end first, then the closed ones from anywhere
        for (k = 0; k < 2; k++) {
            for (i = 0; i < ecr.numEdges; i++) {
                int start, cur, e, n = 0, end;

                if (!ecr.edges[i].isRim || ecr.edges[i].visited)
                    continue;
                for (end = 0; end < 2; end++) {
                    if (ecr.edges[i].visited)
                        break;
                    start = end ? ecr.edges[i].b : ecr.edges[i].a;
                    if (k == 0 && !brk[start])
                        continue;
                    n = 0;
                    cur = start;
                    e = i;
                    V[0] = start;
                    while (n < EC_RIM_MAX_CHAIN) {
                        int nxt = (ecr.edges[e].a == cur) ? ecr.edges[e].b : ecr.edges[e].a;
                        int e2;

                        ecr.edges[e].visited = 1;
                        E[n] = e;
                        V[++n] = nxt;
                        cur = nxt;
                        if (brk[cur] || cur == start)
                            break;
                        e2 = adjList[adjFirst[cur]];
                        if (e2 == e)
                            e2 = adjList[adjFirst[cur] + 1];
                        if (ecr.edges[e2].visited)
                            break;
                        e = e2;
                    }
                    if (n > 0) {
                        float len;
                        int total;

                        // only those that will be chipped: a stretch that goes on into one counts on it
                        if (EC_RimSegs(V, E, n, ec_rimTmp, &len, &total) && len >= 3.0f * EC_TAPER) {
                            ecRimChain_t* ch;

                            EC_GROW(ecr.chains, ecr.numChains, ecr.maxChains, 1);
                            EC_GROW(ecr.chainV, ecr.numChainV, ecr.maxChainV, n + 1);
                            EC_GROW(ecr.chainE, ecr.numChainE, ecr.maxChainE, n + 1);
                            ch = &ecr.chains[ecr.numChains++];
                            ch->firstV = ecr.numChainV;
                            ch->n = n;
                            ch->joint[0] = ch->joint[1] = -1;
                            Com_Memcpy(ecr.chainV + ecr.numChainV, V, sizeof(int) * (n + 1));
                            Com_Memcpy(ecr.chainE + ecr.numChainV, E, sizeof(int) * n);
                            ecr.numChainV += n + 1;
                            ecr.numChainE = ecr.numChainV;
                        }
                    }
                }
            }
        }
    }
    free(adjFirst);
    free(adjList);
    free(brk);
}

/*
A crease that starts at the end pa of a stretch (wa: 0 its ua, 1 its ub), in
line with it, between two curves that go on in the planes of the stretch's
faces and whose borders there run straight away from the edge, with nothing
else drawn in the way: the stretch can go on in it.
*/
static qboolean EC_RimJointFits(int c, int end, const ecEdge_t* A, const vec3_t pa, int wa, int face[2], float cap[2]) {
    const ecRimChain_t* ch = &ecr.chains[c];
    const int* V = ecr.chainV + ch->firstV;
    const int* E = ecr.chainE + ch->firstV;
    int v = V[end ? ch->n : 0], vNext = V[end ? ch->n - 1 : 1];
    const float* P = ecr.wpos[v];
    const ecRimSeg_t* g;
    static int skip[2 * EC_RIM_MAX_CHAIN];
    int numSkip = 0, s, j, total;
    float len;
    vec3_t t, bd;
    qboolean ok = qtrue;

    if (V[0] == V[ch->n] || ecr.vDeg[v] != 1)
        return qfalse;
    if (DistanceSquared(pa, P) > 0.05f * 0.05f)
        return qfalse;
    // in line, the crease leaving the way the stretch arrives
    VectorSubtract(ecr.wpos[vNext], P, t);
    VectorNormalize(t);
    if (DotProduct(A->dir, t) * (wa ? 1.0f : -1.0f) < 0.99f)
        return qfalse;
    if (!EC_RimSegs(V, E, ch->n, ec_rimTmp, &len, &total))
        return qfalse;
    g = &ec_rimTmp[end ? ch->n - 1 : 0];
    face[0] = face[1] = -1;
    for (s = 0; s < 2; s++) {
        for (j = 0; j < 2; j++) {
            if (DotProduct(g->n[s], A->n[j]) > 0.99f)
                face[s] = j;
        }
    }
    if (face[0] < 0 || face[1] < 0 || face[0] == face[1])
        return qfalse;
    for (s = 0; s < 2 && ok; s++) {
        ok = EC_RimBorderDir(v, g->surf[s], g->surf[s], vNext, vNext, A->t[face[s]], bd, &cap[s]) && DotProduct(bd, A->t[face[s]]) > 0.9995f;
        cap[s] = MIN(cap[s], MAX(0.45f * g->h[s], 0.0f));
    }
    if (!ok)
        return qfalse;
    // the crease's own curves are not in the stretch's way
    for (j = 0; j < ch->n; j++) {
        for (s = 0; s < 2; s++) {
            int q;
            for (q = 0; q < numSkip && skip[q] != ec_rimTmp[j].surf[s]; q++)
                ;
            if (q == numSkip)
                skip[numSkip++] = ec_rimTmp[j].surf[s];
        }
    }
    ec_blockSkip = skip;
    ec_numBlockSkip = numSkip;
    ok = !EC_JointBlocked(A, pa, 8.0f * ec.depthScale + 1.0f);
    ec_blockSkip = NULL;
    ec_numBlockSkip = 0;
    return ok;
}

// EC_FindEdgesPass: a crease the stretch could go on in starts at its end pa
static qboolean EC_RimStartsAt(const ecEdge_t* A, const vec3_t pa, int wa) {
    int c, end, face[2];
    float cap[2];

    for (c = 0; c < ecr.numChains; c++) {
        for (end = 0; end < 2; end++) {
            if (EC_RimJointFits(c, end, A, pa, wa, face, cap))
                return qtrue;
        }
    }
    return qfalse;
}

/*
The stretches' ends are known (the first pass): a crease that starts at one
and fits it (EC_RimJointFits) is a joint as two stretches in a row are.
*/
static void EC_FindRimJoints(void) {
    int c, end, a, wa;

    ec_numRimJoints = 0;
    for (c = 0; c < ecr.numChains; c++) {
        ecRimChain_t* ch = &ecr.chains[c];
        const int* V = ecr.chainV + ch->firstV;

        ch->joint[0] = ch->joint[1] = -1;
        if (V[0] == V[ch->n])
            continue;
        for (end = 0; end < 2; end++) {
            const float* P = ecr.wpos[V[end ? ch->n : 0]];
            qboolean done = qfalse;

            for (a = 0; a < ec.numEdges && !done; a++) {
                const ecEdge_t* A = &ec.edges[a];

                for (wa = 0; wa < 2 && !done; wa++) {
                    vec3_t pa;
                    ecRimJoint_t* J;
                    ecJoint_t* jt;
                    int face[2];
                    float cap[2];

                    VectorMA(A->org, wa ? A->ub : A->ua, A->dir, pa);
                    if (DistanceSquared(pa, P) > 0.05f * 0.05f)
                        continue;
                    if (!EC_RimJointFits(c, end, A, pa, wa, face, cap))
                        continue;
                    if (EC_JointAt(A, pa))
                        continue;  // goes on in another stretch already

                    EC_GROW(ec_joints, ec_numJoints, ec_maxJoints, 1);
                    EC_GROW(ec_rimJoints, ec_numRimJoints, ec_maxRimJoints, 1);
                    if (!ec_joints || !ec_rimJoints)
                        return;
                    jt = &ec_joints[ec_numJoints++];
                    VectorCopy(pa, jt->p);
                    VectorCopy(A->dir, jt->dir);
                    VectorCopy(A->n[0], jt->n[0]);
                    VectorCopy(A->n[1], jt->n[1]);
                    J = &ec_rimJoints[ec_numRimJoints];
                    Com_Memset(J, 0, sizeof(*J));
                    J->chain = c;
                    J->end = end;
                    J->edge = a;
                    J->which = wa;
                    J->face[0] = face[0];
                    J->face[1] = face[1];
                    J->cap[0] = cap[0];
                    J->cap[1] = cap[1];
                    ch->joint[end] = ec_numRimJoints++;
                    done = qtrue;
                }
            }
        }
    }
}

// the stretch's last sample is the crease's first: as deep as both allow, or closed
static int EC_JoinRims(void) {
    int i, s, joined = 0;

    for (i = 0; i < ec_numRimJoints; i++) {
        ecRimJoint_t* J = &ec_rimJoints[i];
        const ecEdge_t* A = &ec.edges[J->edge];
        int si = A->firstSample + (J->which ? A->numSamples - 1 : 0);

        J->open = 0;
        if (!A->numSamples)
            continue;
        if (A->join[J->which]) {
            for (s = 0; s < 2; s++) {
                J->d[s] = MIN(ec.sd[J->face[s]][si], J->cap[s]);
                ec.sd[J->face[s]][si] = J->d[s];
            }
            J->open = (J->d[0] >= 0.05f && J->d[1] >= 0.05f);
        }
        if (!J->open) {
            ec.sd[0][si] = ec.sd[1][si] = 0.0f;
            ec.sr[si] = ec.sr2[si] = 0.0f;
            continue;
        }
        joined++;
        if (r_edgeChipDebug->integer & 1) {
            vec3_t at;
            VectorMA(A->org, J->which ? A->ub : A->ua, A->dir, at);
            ri.Printf(PRINT_ALL, "edgechip: joint with a curved rim at (%.1f %.1f %.1f) dir (%.2f %.2f %.2f), cut %.2f %.2f deep\n", at[0], at[1], at[2], A->dir[0], A->dir[1], A->dir[2],
                      J->d[0], J->d[1]);
        }
    }
    return joined;
}

static void EC_BuildRims(void) {
    int s, i, k;
    byte* used = NULL;
    int savedSafety = ec_safety;

    if (!ecr.numChains) {
        EC_FreeRims();
        return;
    }
    ec_safety = 0;
    for (i = 0; i < ecr.numChains; i++) {
        const ecRimChain_t* ch = &ecr.chains[i];
        EC_RimChain(ch, ecr.chainV + ch->firstV, ecr.chainE + ch->firstV, ch->n);
    }

    // the curves again, then their chamfers
    if (ecr.numRims) {
        used = calloc(ec.w->numsurfaces + 1, 1);
        for (i = 0; i < ecr.numSegs; i++)
            used[ecr.segs[i].surf[0]] = used[ecr.segs[i].surf[1]] = 1;
        for (s = 0; s < ec.w->numsurfaces; s++) {
            if (!used[s])
                continue;
            EC_RimFaces(s);
            ec.builds[s].numFaceIndexes = ec.builds[s].numIndexes;
        }
        for (i = 0; i < ecr.numRims; i++)
            EC_RimStrip(&ecr.rims[i]);
        EC_RimLids();
        if (r_edgeChipDebug->integer & 1)
            ri.Printf(PRINT_ALL, "edgechip: curved rims: %d open edges the plain curves did not have\n", EC_RimAudit(used));
    }


    // edgechip_sweep: a crease's notch is open space of its own, like a chipped edge's
    for (i = 0; i < ecr.numRims; i++) {
        const ecRim_t* rim = &ecr.rims[i];
        float reach = 0.0f;
        for (k = 0; k < rim->numSamples; k++)
            reach = MAX(reach, MAX(ecr.samples[rim->firstSample + k].d[0], ecr.samples[rim->firstSample + k].d[1]));
        for (k = 0; k < rim->numSegs; k++) {
            const ecRimSeg_t* g = &ecr.segs[rim->firstSeg + k];
            ECK_AddSeg(ecr.wpos[g->v[0]], ecr.wpos[g->v[1]], reach + 1.0f);
        }
    }
    // the counts stay for the summary
    {
        int numRims = ecr.numRims, numHeld = ecr.numHeld, numTris = ecr.numTris, numSlid = ecr.numSlid, numPinned = ecr.numPinned, numJoined = ecr.numJoined;
        int numLidFaces = ecr.numLidFaces;
        float length = ecr.length;

        EC_FreeRims();
        ecr.numRims = numRims;
        ecr.numHeld = numHeld;
        ecr.numTris = numTris;
        ecr.numSlid = numSlid;
        ecr.numPinned = numPinned;
        ecr.numJoined = numJoined;
        ecr.numLidFaces = numLidFaces;
        ecr.length = length;
    }
    EC_FREE(used);
    ec_safety = savedSafety;
}

/*
=============================================================================
entry
=============================================================================
*/

static void EC_BandBounds(const ecEdge_t* e, int s, vec3_t mins, vec3_t maxs) {
    vec3_t p;
    int i;

    ClearBounds(mins, maxs);
    for (i = 0; i < 4; i++) {
        VectorMA(e->org, (i & 1) ? e->ub : e->ua, e->dir, p);
        if (i & 2)
            VectorMA(p, e->vmax[s], e->t[s], p);
        AddPointToBounds(p, mins, maxs);
    }
}

static qboolean EC_BoundsTouch(const vec3_t mins, const vec3_t maxs, const vec3_t bmins, const vec3_t bmaxs) {
    int i;
    for (i = 0; i < 3; i++) {
        if (mins[i] > bmaxs[i] + 0.1f || maxs[i] < bmins[i] - 0.1f)
            return qfalse;
    }
    return qtrue;
}

/*
=============================================================================
the static buffer: every chipped surface's vertexes and indexes in one VAO,
drawn by index ranges (SF_EDGECHIP), so nothing of it streams per frame
=============================================================================
*/

static srfVert_t* ecv_verts;
static int ecv_numVerts, ecv_maxVerts;
static unsigned* ecv_indexes;
static int ecv_numIndexes, ecv_maxIndexes;

static vao_t* ec_vao;  // of the loaded world; freed with the other VAOs
static int ec_surfacesChipped;  // of the loaded world, for r_effectsStatus

typedef void(APIENTRYP PFN_ECMULTIDRAW)(GLenum mode, const GLsizei* count, GLenum type, const void* const* indices, GLsizei drawcount);
static PFN_ECMULTIDRAW ec_qglMultiDrawElements;

static void EC_FinishSurface(int surfNum, int* addedTris) {
    msurface_t* surf = &ec.w->surfaces[surfNum];
    srfBspSurface_t* orig = (srfBspSurface_t*)surf->data;
    ecBuild_t* b = &ec.builds[surfNum];
    srfEdgeChip_t* chip;
    srfVert_t* verts;
    unsigned* idx;
    int i, base, total, numFace, numChamfer, numStrip;

    if (!b->numIndexes)
        return;

    /*
    faces, lid pieces | chamfers, Vs, inner hulls | sunk faces.  The chamfer
    range drawn for a neighbour starts at the chamfers and stops before the
    sunk faces; the safety nets (Vs, hulls, sunk faces) are the end of either
    range, drawn pushed back in depth (RB_EdgeChipDraw).
    */
    numFace = b->numFaceIndexes + b->numLid;
    numStrip = b->numIndexes - b->numFaceIndexes;
    numChamfer = numStrip + b->numSafe[1];
    total = numFace + numChamfer + b->numSafe[0];

    base = ecv_numVerts;
    EC_GROW(ecv_verts, ecv_numVerts, ecv_maxVerts, b->numVerts);
    EC_GROW(ecv_indexes, ecv_numIndexes, ecv_maxIndexes, total);
    verts = ecv_verts + base;
    Com_Memcpy(verts, b->verts, b->numVerts * sizeof(*verts));
    idx = ecv_indexes + ecv_numIndexes;
    Com_Memcpy(idx, b->indexes, b->numFaceIndexes * sizeof(int));
    Com_Memcpy(idx + b->numFaceIndexes, b->lid, b->numLid * sizeof(int));
    Com_Memcpy(idx + numFace, b->indexes + b->numFaceIndexes, numStrip * sizeof(int));
    Com_Memcpy(idx + numFace + numStrip, b->safe[1], b->numSafe[1] * sizeof(int));
    Com_Memcpy(idx + numFace + numChamfer, b->safe[0], b->numSafe[0] * sizeof(int));

    for (i = 0; i + 2 < total; i += 3) {
        srfVert_t* dv[3];
        dv[0] = &verts[idx[i]];
        dv[1] = &verts[idx[i + 1]];
        dv[2] = &verts[idx[i + 2]];
        R_CalcTangentVectors(dv);
    }

    for (i = 0; i < b->numVerts; i++) {
        vec3_t normal, lightDir;

        R_VaoUnpackNormal(normal, verts[i].normal);
        VectorCopy(normal, lightDir);
        R_LightDirForPoint(verts[i].xyz, lightDir, normal, ec.w);
        R_VaoPackNormal(verts[i].lightdir, lightDir);
        // the chamfer's darkening (lightall, USE_EDGECHIP); 0 everywhere else
        verts[i].lightdir[3] = (int16_t)((1.0f - b->shade[i]) * 32767.0f + 0.5f);
    }

    chip = ri.Hunk_Alloc(sizeof(*chip), h_low);
    chip->surfaceType = SF_EDGECHIP;
    chip->firstIndex = ecv_numIndexes;
    chip->numIndexes = total;
    chip->numNetIndexes = b->numSafe[1] + b->numSafe[0];
    chip->numVerts = b->numVerts;
    for (i = 0; i < total; i++)
        idx[i] += (unsigned)base;
    ecv_numIndexes += total;
    ecv_numVerts += b->numVerts;

    chip->drawnView = -1;
    for (i = 0; i < 3; i++) {
        chip->bounds[0][i] = surf->cullinfo.bounds[0][i] - 4.0f;
        chip->bounds[1][i] = surf->cullinfo.bounds[1][i] + 4.0f;
    }
    if (numChamfer) {
        chip->chamfers = ri.Hunk_Alloc(sizeof(*chip->chamfers), h_low);
        chip->chamfers->surfaceType = SF_EDGECHIP;
        chip->chamfers->firstIndex = chip->firstIndex + numFace;
        chip->chamfers->numIndexes = numChamfer;
        chip->chamfers->numNetIndexes = b->numSafe[1];
        chip->chamfers->numVerts = b->numVerts;
        chip->chamfers->drawnView = -1;
        VectorCopy(chip->bounds[0], chip->chamfers->bounds[0]);
        VectorCopy(chip->bounds[1], chip->chamfers->bounds[1]);
    }

    surf->chipData = (surfaceType_t*)chip;
    // the chamfer faces away from the plane: no plane culling
    surf->cullinfo.type &= ~CULLINFO_PLANE;

    *addedTris += total / 3 - orig->numIndexes / 3;
}

static void EC_CreateVao(void) {
    vao_t* vao;

    ec_vao = NULL;
    if (!ecv_numIndexes)
        return;

    vao = R_CreateVao("EdgeChip", (byte*)ecv_verts, ecv_numVerts * sizeof(srfVert_t), (byte*)ecv_indexes, ecv_numIndexes * sizeof(unsigned), VAO_USAGE_STATIC);

    vao->attribs[ATTR_INDEX_POSITION].enabled = 1;
    vao->attribs[ATTR_INDEX_TEXCOORD].enabled = 1;
    vao->attribs[ATTR_INDEX_LIGHTCOORD].enabled = 1;
    vao->attribs[ATTR_INDEX_NORMAL].enabled = 1;
    vao->attribs[ATTR_INDEX_TANGENT].enabled = 1;
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].enabled = 1;
    vao->attribs[ATTR_INDEX_COLOR].enabled = 1;

    vao->attribs[ATTR_INDEX_POSITION].count = 3;
    vao->attribs[ATTR_INDEX_TEXCOORD].count = 2;
    vao->attribs[ATTR_INDEX_LIGHTCOORD].count = 2;
    vao->attribs[ATTR_INDEX_NORMAL].count = 4;
    vao->attribs[ATTR_INDEX_TANGENT].count = 4;
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].count = 4;
    vao->attribs[ATTR_INDEX_COLOR].count = 4;

    vao->attribs[ATTR_INDEX_POSITION].type = GL_FLOAT;
    vao->attribs[ATTR_INDEX_TEXCOORD].type = GL_FLOAT;
    vao->attribs[ATTR_INDEX_LIGHTCOORD].type = GL_FLOAT;
    vao->attribs[ATTR_INDEX_NORMAL].type = GL_SHORT;
    vao->attribs[ATTR_INDEX_TANGENT].type = GL_SHORT;
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].type = GL_SHORT;
    vao->attribs[ATTR_INDEX_COLOR].type = GL_UNSIGNED_SHORT;

    vao->attribs[ATTR_INDEX_POSITION].normalized = GL_FALSE;
    vao->attribs[ATTR_INDEX_TEXCOORD].normalized = GL_FALSE;
    vao->attribs[ATTR_INDEX_LIGHTCOORD].normalized = GL_FALSE;
    vao->attribs[ATTR_INDEX_NORMAL].normalized = GL_TRUE;
    vao->attribs[ATTR_INDEX_TANGENT].normalized = GL_TRUE;
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].normalized = GL_TRUE;
    vao->attribs[ATTR_INDEX_COLOR].normalized = GL_TRUE;

    vao->attribs[ATTR_INDEX_POSITION].offset = offsetof(srfVert_t, xyz);
    vao->attribs[ATTR_INDEX_TEXCOORD].offset = offsetof(srfVert_t, st);
    vao->attribs[ATTR_INDEX_LIGHTCOORD].offset = offsetof(srfVert_t, lightmap);
    vao->attribs[ATTR_INDEX_NORMAL].offset = offsetof(srfVert_t, normal);
    vao->attribs[ATTR_INDEX_TANGENT].offset = offsetof(srfVert_t, tangent);
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].offset = offsetof(srfVert_t, lightdir);
    vao->attribs[ATTR_INDEX_COLOR].offset = offsetof(srfVert_t, color);

    vao->attribs[ATTR_INDEX_POSITION].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_TEXCOORD].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_LIGHTCOORD].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_NORMAL].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_TANGENT].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_LIGHTDIRECTION].stride = sizeof(srfVert_t);
    vao->attribs[ATTR_INDEX_COLOR].stride = sizeof(srfVert_t);

    Vao_SetVertexPointers(vao);
    R_BindNullVao();

    ec_qglMultiDrawElements = (PFN_ECMULTIDRAW)SDL_GL_GetProcAddress("glMultiDrawElements");
    ec_vao = vao;
}

/*
=============================================================================
back end: the chipped surfaces of a batch are index ranges of the static VAO,
drawn after whatever else the batch holds, with the same stage state
=============================================================================
*/

/*
The safety nets stand a quarter unit behind the faces they back (sunk faces,
inner hulls).  With r_znear 1 that is under two steps of a 24 bit depth
buffer from 1500 units on (a step is about z * z / (znear * 2^24)), and the
depth of two triangles that do not share vertexes differs by a few steps of
rounding at any distance (the window depth is a float near 1, of 24 bits,
and the TAA jitter moves the samples every frame): from there on a net won
the depth test on some frames and flickered through its face.  Sinking the
nets deeper would only move the distance (a quarter unit is a step at 1400,
a unit at 2800) and lose the nets of thin brushes.  So the nets are drawn
apart, after the faces, with a polygon offset of a few steps: an offset in
steps of the depth buffer is a distance that grows with z * z exactly as the
rounding does, so they stay behind at any distance, and the faces, drawn
first, leave the hidden nets to the early depth test.  Each pass draws them
with the same offset (depth prepass, GL_EQUAL stages, caustics), so the
depths agree between passes.  Through a crack a net is still nearer than
whatever is behind its brush, by the brush's thickness, less those few steps.
*/

#define ECD_MAX_RANGES 4096

typedef struct {
    GLsizei counts[ECD_MAX_RANGES];
    const void* offsets[ECD_MAX_RANGES];
    int numRanges;
    int lastEnd;  // index after the last range, to merge neighbours
} ecdRanges_t;

static struct {
    ecdRanges_t solid, net;  // chips, chamfers | safety nets
    int numIndexes, numVerts;
    float netFactor, netUnits;
} ecd;
static int ecd_netModified = -1;  // r_edgeChipNetOffset's modificationCount when parsed

void RB_EdgeChipReset(void) {
    ecd.solid.numRanges = ecd.net.numRanges = 0;
    ecd.solid.lastEnd = ecd.net.lastEnd = -1;
    ecd.numIndexes = ecd.numVerts = 0;
}

qboolean RB_EdgeChipPending(void) {
    return ecd.solid.numRanges > 0 || ecd.net.numRanges > 0;
}

int RB_EdgeChipPendingIndexes(void) {
    return ecd.numIndexes;
}

int RB_EdgeChipPendingVerts(void) {
    return ecd.numVerts;
}

static void ECD_AddRange(ecdRanges_t* r, int first, int num) {
    if (num <= 0)
        return;
    if (r->numRanges && r->lastEnd == first) {
        r->counts[r->numRanges - 1] += num;
    } else {
        r->counts[r->numRanges] = num;
        r->offsets[r->numRanges] = BUFFER_OFFSET(first * sizeof(unsigned));
        r->numRanges++;
    }
    r->lastEnd = first + num;
}

void RB_SurfaceEdgeChip(srfEdgeChip_t* surf) {
    int numSolid;

    if (!ec_vao || !surf->numIndexes)
        return;

    if (ecd.solid.numRanges >= ECD_MAX_RANGES || ecd.net.numRanges >= ECD_MAX_RANGES) {
        RB_EndSurface();
        RB_BeginSurface(tess.shader, tess.fogNum, tess.cubemapIndex);
    }

    tess.dlightBits |= surf->dlightBits;
    tess.pshadowBits |= surf->pshadowBits;

    numSolid = surf->numIndexes - surf->numNetIndexes;
    ECD_AddRange(&ecd.solid, surf->firstIndex, numSolid);
    ECD_AddRange(&ecd.net, surf->firstIndex + numSolid, surf->numNetIndexes);
    ecd.numIndexes += surf->numIndexes;
    ecd.numVerts += surf->numVerts;
}

static void ECD_Draw(const ecdRanges_t* r) {
    int i;

    if (!r->numRanges)
        return;
    if (ec_qglMultiDrawElements) {
        ec_qglMultiDrawElements(GL_TRIANGLES, r->counts, GL_UNSIGNED_INT, r->offsets, r->numRanges);
    } else {
        for (i = 0; i < r->numRanges; i++)
            qglDrawElements(GL_TRIANGLES, r->counts[i], GL_UNSIGNED_INT, r->offsets[i]);
    }
}

void RB_EdgeChipDraw(void) {
    vao_t* prev = glState.currentVao;

    if (!RB_EdgeChipPending() || !ec_vao)
        return;

    R_BindVao(ec_vao);
    if (glRefConfig.intelGraphics || !glRefConfig.vertexArrayObject)
        qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ec_vao->indexesIBO);

    ECD_Draw(&ecd.solid);

    if (ecd.net.numRanges) {
        if (ecd_netModified != r_edgeChipNetOffset->modificationCount) {
            ecd_netModified = r_edgeChipNetOffset->modificationCount;
            ecd.netFactor = ecd.netUnits = 0.0f;
            sscanf(r_edgeChipNetOffset->string, "%f %f", &ecd.netFactor, &ecd.netUnits);
        }
        if (ecd.netFactor != 0.0f || ecd.netUnits != 0.0f) {
            // (no chipped surface has a polygonOffset shader, and no pass that draws one leaves the offset on)
            qglEnable(GL_POLYGON_OFFSET_FILL);
            qglPolygonOffset(ecd.netFactor, ecd.netUnits);
            ECD_Draw(&ecd.net);
            qglPolygonOffset(r_offsetFactor->value, r_offsetUnits->value);
            qglDisable(GL_POLYGON_OFFSET_FILL);
        } else {
            ECD_Draw(&ecd.net);
        }
    }

    if (prev && prev != ec_vao)
        R_BindVao(prev);
}

/*
=============================================================================
r_edgeChipDebug 2: camera views of the chipped edges, for edgechip_sweep
(from open space, with a clear line to a point of the edge, at the stretch's
ends and along it, from every side of the edge's open wedge)
=============================================================================
*/

#define EC_DEBUG_CAMS 2400

static qboolean EC_ClearLine(const vec3_t from, const vec3_t to) {
    vec3_t d, p;
    float len, x;

    VectorSubtract(to, from, d);
    len = VectorNormalize(d);
    for (x = 0.0f; x < len - 3.0f; x += 4.0f) {
        VectorMA(from, x, d, p);
        if (EC_PointInSolid(p))
            return qfalse;
    }
    return qtrue;
}

static void EC_WriteCams(void) {
    char* buf;
    int size = 0, maxSize = EC_DEBUG_CAMS * 96 + 256, e, k, numCams = 0;
    float keep;
    char name[MAX_QPATH];

    if (!ec.numEdges)
        return;
    buf = malloc(maxSize);
    if (!buf)
        return;
    keep = MIN(1.0f, (float)EC_DEBUG_CAMS / (4.0f * ec.numEdges));

    for (e = 0; e < ec.numEdges && numCams < EC_DEBUG_CAMS; e++) {
        const ecEdge_t* ed = &ec.edges[e];
        vec3_t e1, e2;
        float amax;

        if (EC_Rand(ed->seed + 991, e) >= keep)
            continue;

        // the open wedge around the edge, from face 0's plane to face 1's
        VectorCopy(ed->n[0], e1);
        VectorScale(ed->t[0], -1.0f, e2);
        amax = atan2(DotProduct(ed->t[1], e2), DotProduct(ed->t[1], e1));
        if (amax < 0.0f)
            amax += 2.0f * M_PI;

        for (k = 0; k < 4 && numCams < EC_DEBUG_CAMS; k++) {
            float r0 = EC_Rand(ed->seed + 1001, e * 8 + k), r1 = EC_Rand(ed->seed + 1003, e * 8 + k);
            float r2 = EC_Rand(ed->seed + 1007, e * 8 + k), r3 = EC_Rand(ed->seed + 1009, e * 8 + k);
            float u, a, tilt, dist, fov;
            vec3_t target, dir, cam, ang;
            int tries;

            u = (k == 0) ? ed->ua + 2.0f : (k == 1) ? ed->ub - 2.0f : ed->ua + (ed->ub - ed->ua) * r0;
            VectorMA(ed->org, u, ed->dir, target);
            VectorMA(target, 0.25f, ed->bis, target);
            fov = (k & 1) ? 100.0f : 70.0f;

            for (tries = 0; tries < 4; tries++) {
                a = (float)(-M_PI / 2.0) + 0.12f + (amax + (float)(M_PI / 2.0) - 0.24f) * fmodf(r1 + 0.37f * tries, 1.0f);
                tilt = (r2 - 0.5f) * 1.1f;
                dist = 32.0f + 128.0f * fmodf(r3 + 0.29f * tries, 1.0f);
                VectorScale(e1, cos(a) * cos(tilt), dir);
                VectorMA(dir, sin(a) * cos(tilt), e2, dir);
                VectorMA(dir, sin(tilt), ed->dir, dir);
                VectorMA(target, dist, dir, cam);
                if (EC_PointInSolid(cam) || !EC_ClearLine(cam, target))
                    continue;
                {
                    vec3_t look;
                    VectorSubtract(target, cam, look);
                    vectoangles(look, ang);
                }
                if (size + 96 < maxSize) {
                    size += Com_sprintf(buf + size, maxSize - size, "%.2f %.2f %.2f %.2f %.2f %.0f\n", cam[0], cam[1], cam[2], ang[PITCH], ang[YAW], fov);
                    numCams++;
                }
                break;
            }
        }
    }

    Com_sprintf(name, sizeof(name), "edgechip/%s_cams.txt", ec.w->baseName);
    ri.FS_WriteFile(name, buf, size);
    ri.Printf(PRINT_ALL, "edgechip: %d cameras written to %s\n", numCams, name);
    free(buf);
}

/*
r_edgeChipDebug 2 also keeps copies of the brush data and the open stretches
after the load, so edgechip_sweep can tell a chip's own notch (open space
within reach of a chipped edge) from a hole (a ray through solid elsewhere).
*/

#define ECK_HASH 65536
#define ECK_CELL 32.0f

static struct {
    qboolean valid;
    dnode_t* nodes;
    dleaf_t* leafs;
    int* leafBrushes;
    dbrush_t* brushes;
    dbrushside_t* sides;
    byte* brushSolid;
    int numNodes, numLeafs, numLeafBrushes, numBrushes, numBrushSides;
    float* st;  // per stretch: org, dir, ua, ub, reach
    int numSt;
    int head[ECK_HASH];
    int* entSt;
    int* entCell[3];
    int* entNext;
    int numEnt, maxEnt;
} eck;

static void ECK_Free(void) {
    int i;

    EC_FREE(eck.nodes);
    EC_FREE(eck.leafs);
    EC_FREE(eck.leafBrushes);
    EC_FREE(eck.brushes);
    EC_FREE(eck.sides);
    EC_FREE(eck.brushSolid);
    EC_FREE(eck.st);
    EC_FREE(eck.entSt);
    EC_FREE(eck.entNext);
    for (i = 0; i < 3; i++)
        EC_FREE(eck.entCell[i]);
    eck.numEnt = eck.maxEnt = 0;
    eck.valid = qfalse;
}

static void* ECK_Copy(const void* src, size_t size) {
    void* p = malloc(size + 1);
    if (p && size)
        Com_Memcpy(p, src, size);
    return p;
}

static unsigned ECK_CellHash(int x, int y, int z) {
    return EC_Hash((unsigned)x * 73856093U ^ (unsigned)y * 19349663U ^ (unsigned)z * 83492791U) & (ECK_HASH - 1);
}

static void ECK_AddEnt(int st, int x, int y, int z) {
    unsigned h = ECK_CellHash(x, y, z);
    int i;

    if (eck.numEnt + 1 > eck.maxEnt) {
        int newMax = eck.maxEnt ? eck.maxEnt * 2 : 65536;
        int** arrays[5] = {&eck.entSt, &eck.entCell[0], &eck.entCell[1], &eck.entCell[2], &eck.entNext};
        for (i = 0; i < 5; i++) {
            int* np = malloc(newMax * sizeof(int));
            if (!np)
                return;
            if (*arrays[i]) {
                Com_Memcpy(np, *arrays[i], eck.numEnt * sizeof(int));
                free(*arrays[i]);
            }
            *arrays[i] = np;
        }
        eck.maxEnt = newMax;
    }
    eck.entSt[eck.numEnt] = st;
    eck.entCell[0][eck.numEnt] = x;
    eck.entCell[1][eck.numEnt] = y;
    eck.entCell[2][eck.numEnt] = z;
    eck.entNext[eck.numEnt] = eck.head[h];
    eck.head[h] = eck.numEnt;
    eck.numEnt++;
}

static void EC_KeepForSweep(void) {
    int e, i, k;

    ECK_Free();
    eck.nodes = ECK_Copy(ec.nodes, ec.numNodes * sizeof(dnode_t));
    eck.leafs = ECK_Copy(ec.leafs, ec.numLeafs * sizeof(dleaf_t));
    eck.leafBrushes = ECK_Copy(ec.leafBrushes, ec.numLeafBrushes * sizeof(int));
    eck.brushes = ECK_Copy(ec.brushes, ec.numBrushes * sizeof(dbrush_t));
    eck.sides = ECK_Copy(ec.sides, ec.numBrushSides * sizeof(dbrushside_t));
    // only brushes that hide what is behind them: a side drawn, none translucent (clip, caulk only, glass do not)
    eck.brushSolid = ECK_Copy(ec.brushSolid, ec.numBrushes);
    if (eck.brushSolid) {
        int b;
        for (b = 0; b < ec.numBrushes; b++) {
            if (eck.brushSolid[b])
                eck.brushSolid[b] = (EC_BrushLook(b) & (EC_LOOK_SHOWS | EC_LOOK_CLEAR)) == EC_LOOK_SHOWS;
        }
    }
    eck.st = malloc((ec.numEdges + 1) * 9 * sizeof(float));
    if (!eck.nodes || !eck.leafs || !eck.leafBrushes || !eck.brushes || !eck.sides || !eck.brushSolid || !eck.st) {
        ECK_Free();
        return;
    }
    eck.numNodes = ec.numNodes;
    eck.numLeafs = ec.numLeafs;
    eck.numLeafBrushes = ec.numLeafBrushes;
    eck.numBrushes = ec.numBrushes;
    eck.numBrushSides = ec.numBrushSides;
    for (i = 0; i < ECK_HASH; i++)
        eck.head[i] = -1;

    eck.numSt = ec.numEdges;
    for (e = 0; e < ec.numEdges; e++) {
        const ecEdge_t* ed = &ec.edges[e];
        float* st = eck.st + e * 9;
        float reach = 0.0f;
        vec3_t mins, maxs, p;
        int x, y, z, lo[3], hi[3];

        for (k = 0; k < ed->numSamples; k++) {
            int si = ed->firstSample + k;
            reach = MAX(reach, MAX(ec.sd[0][si], ec.sd[1][si]) + MAX(ec.sr[si], ec.sr2[si]));
        }
        reach += 1.0f;
        VectorCopy(ed->org, st);
        VectorCopy(ed->dir, st + 3);
        st[6] = ed->ua;
        st[7] = ed->ub;
        st[8] = reach;

        ClearBounds(mins, maxs);
        VectorMA(ed->org, ed->ua, ed->dir, p);
        AddPointToBounds(p, mins, maxs);
        VectorMA(ed->org, ed->ub, ed->dir, p);
        AddPointToBounds(p, mins, maxs);
        for (i = 0; i < 3; i++) {
            lo[i] = (int)floor((mins[i] - reach - 1.0f) / ECK_CELL);
            hi[i] = (int)floor((maxs[i] + reach + 1.0f) / ECK_CELL);
        }
        for (x = lo[0]; x <= hi[0]; x++)
            for (y = lo[1]; y <= hi[1]; y++)
                for (z = lo[2]; z <= hi[2]; z++)
                    ECK_AddEnt(e, x, y, z);
    }
    eck.valid = qtrue;
}

// one more line a chip may have opened space along (the curved rims come after the stretches)
static void ECK_AddSeg(const vec3_t a, const vec3_t b, float reach) {
    float* st;
    vec3_t dir, mins, maxs;
    float len;
    int i, x, y, z, lo[3], hi[3];

    if (!eck.valid)
        return;
    st = realloc(eck.st, (eck.numSt + 1) * 9 * sizeof(float));
    if (!st)
        return;
    eck.st = st;
    st += eck.numSt * 9;
    VectorSubtract(b, a, dir);
    len = VectorNormalize(dir);
    VectorCopy(a, st);
    VectorCopy(dir, st + 3);
    st[6] = 0.0f;
    st[7] = len;
    st[8] = reach;
    ClearBounds(mins, maxs);
    AddPointToBounds(a, mins, maxs);
    AddPointToBounds(b, mins, maxs);
    for (i = 0; i < 3; i++) {
        lo[i] = (int)floor((mins[i] - reach - 1.0f) / ECK_CELL);
        hi[i] = (int)floor((maxs[i] + reach + 1.0f) / ECK_CELL);
    }
    for (x = lo[0]; x <= hi[0]; x++)
        for (y = lo[1]; y <= hi[1]; y++)
            for (z = lo[2]; z <= hi[2]; z++)
                ECK_AddEnt(eck.numSt, x, y, z);
    eck.numSt++;
}

// within reach of a chipped edge: open space a chip may have made
static qboolean ECK_NearChip(const vec3_t p) {
    int x = (int)floor(p[0] / ECK_CELL), y = (int)floor(p[1] / ECK_CELL), z = (int)floor(p[2] / ECK_CELL);
    int i;

    for (i = eck.head[ECK_CellHash(x, y, z)]; i >= 0; i = eck.entNext[i]) {
        const float* st;
        vec3_t d;
        float u, r2;

        if (eck.entCell[0][i] != x || eck.entCell[1][i] != y || eck.entCell[2][i] != z)
            continue;
        st = eck.st + eck.entSt[i] * 9;
        VectorSubtract(p, st, d);
        u = DotProduct(d, st + 3);
        if (u < st[6] - 1.0f || u > st[7] + 1.0f)
            continue;
        r2 = DotProduct(d, d) - u * u;
        if (r2 <= st[8] * st[8])
            return qtrue;
    }
    return qfalse;
}

// EC_PointInSolid on the kept copies (brushes that show)
static qboolean ECK_PointInSolid(const vec3_t p) {
    qboolean r;

    ec.w = tr.world;
    ec.nodes = eck.nodes;
    ec.numNodes = eck.numNodes;
    ec.leafs = eck.leafs;
    ec.numLeafs = eck.numLeafs;
    ec.leafBrushes = eck.leafBrushes;
    ec.numLeafBrushes = eck.numLeafBrushes;
    ec.brushes = eck.brushes;
    ec.numBrushes = eck.numBrushes;
    ec.sides = eck.sides;
    ec.numBrushSides = eck.numBrushSides;
    ec.brushSolid = eck.brushSolid;
    r = EC_PointInSolid(p);
    ec.nodes = NULL;
    ec.numNodes = 0;
    ec.brushSolid = NULL;
    return r;
}

// r_edgeChipDebugPoint: the plain and chipped triangles of the surfaces near a point, as an OBJ
static void EC_DumpNear(void) {
    vec3_t c;
    float r;
    char* buf;
    int size = 0, maxSize = 32 * 1024 * 1024, s, i, base = 1;
    char name[MAX_QPATH];

    if (sscanf(r_edgeChipDebugPoint->string, "%f %f %f %f", &c[0], &c[1], &c[2], &r) != 4)
        return;
    buf = malloc(maxSize);
    if (!buf)
        return;

    for (s = 0; s < ec.w->numsurfaces && size < maxSize - 65536; s++) {
        msurface_t* surf = &ec.w->surfaces[s];
        srfBspSurface_t* cv = (srfBspSurface_t*)surf->data;
        srfEdgeChip_t* chip = (srfEdgeChip_t*)surf->chipData;
        int k;

        if (!ec.surfOk[s] && !chip && !(cv && cv->surfaceType == SF_GRID && cv->verts && cv->indexes))
            continue;
        for (k = 0; k < 3; k++) {
            if (c[k] < surf->cullinfo.bounds[0][k] - r || c[k] > surf->cullinfo.bounds[1][k] + r)
                break;
        }
        if (k < 3)
            continue;

        size += Com_sprintf(buf + size, maxSize - size, "g plain_%d\n", s);
        for (i = 0; i < cv->numVerts && size < maxSize - 256; i++)
            size += Com_sprintf(buf + size, maxSize - size, "v %.4f %.4f %.4f\n", cv->verts[i].xyz[0], cv->verts[i].xyz[1], cv->verts[i].xyz[2]);
        for (i = 0; i + 2 < cv->numIndexes && size < maxSize - 256; i += 3)
            size += Com_sprintf(buf + size, maxSize - size, "f %d %d %d\n", base + cv->indexes[i], base + cv->indexes[i + 1], base + cv->indexes[i + 2]);
        base += cv->numVerts;

        if (!chip)
            continue;
        {
            int lo = 0x7fffffff, hi = -1;
            for (i = 0; i < chip->numIndexes; i++) {
                lo = MIN(lo, (int)ecv_indexes[chip->firstIndex + i]);
                hi = MAX(hi, (int)ecv_indexes[chip->firstIndex + i]);
            }
            size += Com_sprintf(buf + size, maxSize - size, "g chip_%d\n", s);
            for (i = lo; i <= hi && size < maxSize - 256; i++)
                size += Com_sprintf(buf + size, maxSize - size, "v %.4f %.4f %.4f\n", ecv_verts[i].xyz[0], ecv_verts[i].xyz[1], ecv_verts[i].xyz[2]);
            {
                // in the order EC_FinishSurface wrote them: cut faces and lid pieces, chamfers, Vs, inner hulls, sunk faces
                const ecBuild_t* b = &ec.builds[s];
                int chamfer = b->numFaceIndexes + b->numLid, v = chamfer + b->numIndexes - b->numFaceIndexes;
                int part[4] = {chamfer, v, v + b->hullFrom, v + b->numSafe[1]};
                static const char* partName[4] = {"chamfer", "v", "hull", "sunk"};

                for (i = 0; i + 2 < chip->numIndexes && size < maxSize - 256; i += 3) {
                    for (k = 0; k < 4; k++) {
                        if (i == part[k] && i + 2 < (k < 3 ? part[k + 1] : chip->numIndexes))
                            size += Com_sprintf(buf + size, maxSize - size, "g chip_%d_%s\n", s, partName[k]);
                    }
                    size += Com_sprintf(buf + size, maxSize - size, "f %d %d %d\n", base + ecv_indexes[chip->firstIndex + i] - lo,
                                        base + ecv_indexes[chip->firstIndex + i + 1] - lo, base + ecv_indexes[chip->firstIndex + i + 2] - lo);
                }
            }
            base += hi - lo + 1;
        }
    }

    Com_sprintf(name, sizeof(name), "edgechip/%s_near.obj", ec.w->baseName);
    ri.FS_WriteFile(name, buf, size);
    ri.Printf(PRINT_ALL, "edgechip: wrote %s\n", name);
    free(buf);
}

static int EC_PairCmp(const void* a, const void* b) {
    const int* pa = a;
    const int* pb = b;
    if (pa[0] != pb[0])
        return pa[0] - pb[0];
    return pa[1] - pb[1];
}

// each chipped surface's partners, and the list of surfaces drawn chipped in a view
static msurface_t** ecv_drawn;
static int ecv_numDrawn, ecv_maxDrawn;

static void EC_LinkPartners(void) {
    int i, j;

    ecv_drawn = ri.Hunk_Alloc(sizeof(*ecv_drawn) * (ec.w->numsurfaces + 1), h_low);
    ecv_maxDrawn = ec.w->numsurfaces;
    ecv_numDrawn = 0;
    if (!ec.numPairs)
        return;

    qsort(ec.pairs, ec.numPairs / 2, 2 * sizeof(int), EC_PairCmp);
    for (i = 0; i < ec.numPairs;) {
        int sn = ec.pairs[i], n = 0;
        srfEdgeChip_t* chip = (srfEdgeChip_t*)ec.w->surfaces[sn].chipData;

        for (j = i; j < ec.numPairs && ec.pairs[j] == sn; j += 2) {
            if (j == i || ec.pairs[j + 1] != ec.pairs[j - 1])
                n++;
        }
        if (chip) {
            int k = 0;
            chip->partners = ri.Hunk_Alloc(sizeof(*chip->partners) * n, h_low);
            for (j = i; j < ec.numPairs && ec.pairs[j] == sn; j += 2) {
                if (j == i || ec.pairs[j + 1] != ec.pairs[j - 1])
                    chip->partners[k++] = &ec.w->surfaces[ec.pairs[j + 1]];
            }
            chip->numPartners = k;
        }
        while (i < ec.numPairs && ec.pairs[i] == sn)
            i += 2;
    }
}

void R_EdgeChipDrawn(msurface_t* surf) {
    srfEdgeChip_t* chip = (srfEdgeChip_t*)surf->chipData;

    chip->drawnView = tr.viewCount;
    if (ecv_drawn && ecv_numDrawn < ecv_maxDrawn)
        ecv_drawn[ecv_numDrawn++] = surf;
}

void R_EdgeChipBeginView(void) {
    ecv_numDrawn = 0;
}

/*
A chipped surface's cut is closed by the chamfers of both faces of each edge;
a neighbour that is not drawn chipped in this view (outside the frustum or the
PVS, or plain because it is far) still has its chamfers drawn, once.
*/
void R_EdgeChipEndView(void) {
    int i, j;

    if (tr.viewParms.flags & (VPF_SHADOWMAP | VPF_DEPTHSHADOW))
        return;
    for (i = 0; i < ecv_numDrawn; i++) {
        const srfEdgeChip_t* chip = (const srfEdgeChip_t*)ecv_drawn[i]->chipData;

        for (j = 0; j < chip->numPartners; j++) {
            msurface_t* p = chip->partners[j];
            srfEdgeChip_t* pc = (srfEdgeChip_t*)p->chipData;

            if (!pc || !pc->chamfers || pc->drawnView == tr.viewCount || pc->chamfers->drawnView == tr.viewCount)
                continue;
            pc->chamfers->drawnView = tr.viewCount;
            pc->chamfers->dlightBits = 0;
            pc->chamfers->pshadowBits = 0;
            R_AddDrawSurf((surfaceType_t*)pc->chamfers, p->shader, p->fogIndex, 0, 0, p->cubemapIndex);
        }
    }
    ecv_numDrawn = 0;
}

/*
The cut faces of a surface, without T junctions: a vertex of one polygon that
lies on an edge of another (where a cut met a polygon its neighbour kept
whole, or split it at the edge line) goes into that edge too, or the two
would leave a crack of sparkling pixels along it.  A polygon that took such
vertexes is fanned from its centre.
*/
#define EC_TJ_CELL 8.0f
#define EC_TJ_HASH 4096
#define EC_TJ_TOL 0.01f

static int ec_tjHead[EC_TJ_HASH];
static int* ec_tjNext;
static int* ec_tjCell[2];
static int ec_tjMax;
static ecVert_t ec_tjLoop[EC_MAX_LOOP];

static unsigned EC_TjHash(int x, int y) {
    return EC_Hash((unsigned)x * 73856093U ^ (unsigned)y * 19349663U) & (EC_TJ_HASH - 1);
}

static void EC_EmitFaces(const ecPolys_t* pl, ecBuild_t* b, const vec3_t normal) {
    int a0, a1, i, p, numFixed = 0;

    EC_PlaneAxes(normal, &a0, &a1);

    if (pl->numV > ec_tjMax) {
        EC_FREE(ec_tjNext);
        EC_FREE(ec_tjCell[0]);
        EC_FREE(ec_tjCell[1]);
        ec_tjNext = malloc(pl->numV * sizeof(int));
        ec_tjCell[0] = malloc(pl->numV * sizeof(int));
        ec_tjCell[1] = malloc(pl->numV * sizeof(int));
        ec_tjMax = pl->numV;
    }
    if (!ec_tjNext || !ec_tjCell[0] || !ec_tjCell[1]) {
        ec_tjMax = 0;
        return;
    }
    for (i = 0; i < EC_TJ_HASH; i++)
        ec_tjHead[i] = -1;
    for (i = 0; i < pl->numV; i++) {
        int x = (int)floor(pl->v[i].xyz[a0] / EC_TJ_CELL), y = (int)floor(pl->v[i].xyz[a1] / EC_TJ_CELL), o;
        unsigned h = EC_TjHash(x, y);

        // each position once: the polygons share their corners
        for (o = ec_tjHead[h]; o >= 0 && !VectorCompare(pl->v[o].xyz, pl->v[i].xyz); o = ec_tjNext[o])
            ;
        if (o >= 0)
            continue;
        ec_tjCell[0][i] = x;
        ec_tjCell[1][i] = y;
        ec_tjNext[i] = ec_tjHead[h];
        ec_tjHead[h] = i;
    }

    for (p = 0; p < pl->numP; p++) {
        const ecVert_t* v = pl->v + pl->first[p];
        int n = pl->count[p], k, nl = 0, inserted = 0, i0 = -1;

        for (k = 0; k < n && nl < EC_MAX_LOOP - 1; k++) {
            const float* A = v[k].xyz;
            const float* B = v[(k + 1) % n].xyz;
            vec3_t ab;
            float len2, len, ts[64];
            int idx[64], numT = 0, x, y, x0, x1, y0, y1, m;

            ec_tjLoop[nl++] = v[k];
            VectorSubtract(B, A, ab);
            len2 = DotProduct(ab, ab);
            if (len2 < 1e-6f)
                continue;
            len = sqrt(len2);
            {
                // the cells along the line: by columns of the major axis, the minor range the line covers in each
                int ma = (fabs(ab[a0]) >= fabs(ab[a1])) ? a0 : a1, mi = (ma == a0) ? a1 : a0;
                float lo = MIN(A[ma], B[ma]) - EC_TJ_TOL, hi = MAX(A[ma], B[ma]) + EC_TJ_TOL;

                x0 = (int)floor(lo / EC_TJ_CELL);
                x1 = (int)floor(hi / EC_TJ_CELL);
                for (x = x0; x <= x1; x++) {
                    float c0 = MAX((float)x * EC_TJ_CELL, lo), c1 = MIN((float)(x + 1) * EC_TJ_CELL, hi);
                    float m0, m1;

                    if (fabs(ab[ma]) > 1e-6f) {
                        m0 = A[mi] + (c0 - A[ma]) / ab[ma] * ab[mi];
                        m1 = A[mi] + (c1 - A[ma]) / ab[ma] * ab[mi];
                    } else {
                        m0 = A[mi];
                        m1 = B[mi];
                    }
                    y0 = (int)floor((MAX(MIN(m0, m1), MIN(A[mi], B[mi])) - EC_TJ_TOL) / EC_TJ_CELL);
                    y1 = (int)floor((MIN(MAX(m0, m1), MAX(A[mi], B[mi])) + EC_TJ_TOL) / EC_TJ_CELL);
                for (y = y0; y <= y1; y++) {
                    int cx = (ma == a0) ? x : y, cy = (ma == a0) ? y : x;
                    for (i = ec_tjHead[EC_TjHash(cx, cy)]; i >= 0; i = ec_tjNext[i]) {
                        const float* P = pl->v[i].xyz;
                        vec3_t ap, off;
                        float t;

                        if (ec_tjCell[0][i] != cx || ec_tjCell[1][i] != cy)
                            continue;
                        VectorSubtract(P, A, ap);
                        t = DotProduct(ap, ab) / len2;
                        if (t * len < 0.002f || (1.0f - t) * len < 0.002f)
                            continue;
                        VectorMA(ap, -t, ab, off);
                        if (DotProduct(off, off) > EC_TJ_TOL * EC_TJ_TOL)
                            continue;
                        for (m = 0; m < numT && fabs(ts[m] - t) * len > 0.002f; m++)
                            ;
                        if (m < numT || numT >= (int)ARRAY_LEN(ts))
                            continue;
                        ts[numT] = t;
                        idx[numT] = i;
                        numT++;
                    }
                }
                }
            }
            // in order along the edge
            for (m = 1; m < numT; m++) {
                int j;
                for (j = m; j > 0 && ts[j - 1] > ts[j]; j--) {
                    float tt = ts[j];
                    int ti = idx[j];
                    ts[j] = ts[j - 1];
                    idx[j] = idx[j - 1];
                    ts[j - 1] = tt;
                    idx[j - 1] = ti;
                }
            }
            for (m = 0; m < numT && nl < EC_MAX_LOOP - 1; m++)
                ec_tjLoop[nl++] = pl->v[idx[m]];
            inserted += numT;
        }

        if (!inserted) {
            for (k = 1; k + 1 < n; k++) {
                if (EC_TriArea2(v[0].xyz, v[k].xyz, v[k + 1].xyz) < 1e-8f)
                    continue;
                if (i0 < 0)
                    i0 = EC_BuildVert(b, &v[0], normal, 1.0f);
                EC_BuildTri(b, i0, EC_BuildVert(b, &v[k], normal, 1.0f), EC_BuildVert(b, &v[k + 1], normal, 1.0f));
            }
            continue;
        }

        // fanned from the centre of the polygon's own corners
        {
            ecVert_t c;
            int ic;

            Com_Memset(&c, 0, sizeof(c));
            for (k = 0; k < n; k++) {
                VectorAdd(c.xyz, v[k].xyz, c.xyz);
                c.st[0] += v[k].st[0];
                c.st[1] += v[k].st[1];
                c.lm[0] += v[k].lm[0];
                c.lm[1] += v[k].lm[1];
                c.color[0] += v[k].color[0];
                c.color[1] += v[k].color[1];
                c.color[2] += v[k].color[2];
                c.color[3] += v[k].color[3];
            }
            VectorScale(c.xyz, 1.0f / n, c.xyz);
            c.st[0] /= n;
            c.st[1] /= n;
            c.lm[0] /= n;
            c.lm[1] /= n;
            Vector4Scale(c.color, 1.0f / n, c.color);
            ic = EC_BuildVert(b, &c, normal, 1.0f);
            for (k = 0; k < nl; k++) {
                const ecVert_t* va = &ec_tjLoop[k];
                const ecVert_t* vb = &ec_tjLoop[(k + 1) % nl];
                if (EC_TriArea2(c.xyz, va->xyz, vb->xyz) < 1e-10f)
                    continue;
                EC_BuildTri(b, ic, EC_BuildVert(b, va, normal, 1.0f), EC_BuildVert(b, vb, normal, 1.0f));
            }
            numFixed++;
        }
    }
    ec.numTJunctionPolys += numFixed;
}

/*
Safety nets, never seen while the chipped geometry is whole: a copy of each
chipped surface sunk a quarter unit into its brush, without the strips its
chips cut (cracks across the face show it, in the face's own texture), and
under every chipped stretch a V deeper than the chamfer, closed at both ends
(cracks in or around the chamfer show that).  Either way nothing behind the
wall can be seen through the chipped edges.  They are drawn after the faces
with a polygon offset (RB_EdgeChipDraw): a quarter unit is under two steps
of the depth buffer far off, where a net would win over its face on some
frames.
*/
#define EC_BACKSTOP_SINK 0.25f
#define EC_BACKSTOP_MARGIN 0.25f

static void EC_EmitPolyFan(ecBuild_t* b, const ecPoly_t* q, const vec3_t normal, float sink) {
    int k, i0 = -1;
    ecVert_t v[EC_MAX_PPTS];

    for (k = 0; k < q->n; k++) {
        v[k] = q->v[k];
        VectorMA(v[k].xyz, -sink, normal, v[k].xyz);
    }
    for (k = 1; k + 1 < q->n; k++) {
        if (EC_TriArea2(v[0].xyz, v[k].xyz, v[k + 1].xyz) < 1e-8f)
            continue;
        if (i0 < 0)
            i0 = EC_BuildVert(b, &v[0], normal, 1.0f);
        EC_BuildTri(b, i0, EC_BuildVert(b, &v[k], normal, 1.0f), EC_BuildVert(b, &v[k + 1], normal, 1.0f));
    }
}

static void EC_FaceBackstop(int surfNum, ecBuild_t* b, const vec3_t normal) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[surfNum].data;
    ecPolys_t pl[2];
    int cur = 0, i, k, p;

    Com_Memset(pl, 0, sizeof(pl));
    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        ecVert_t v[3];
        for (k = 0; k < 3; k++)
            EC_UnpackVert(&cv->verts[cv->indexes[i + k]], &v[k]);
        EC_PolysAdd(&pl[0], v, 3);
    }

    // take out each chipped strip: u in [ua, ub] and w from the edge line to the deepest cut, with a margin
    for (i = 0; i < ec.surfNumBands[surfNum]; i++) {
        int band = ec.bandEdge[ec.surfFirstBand[surfNum] + i];
        const ecEdge_t* e = &ec.edges[band >> 1];
        const float* t = e->t[band & 1];
        float orgU, orgT, wmax;

        if (e->dropped)
            continue;
        orgU = DotProduct(e->org, e->dir);
        orgT = DotProduct(e->org, t);
        wmax = e->vmax[band & 1] + EC_BACKSTOP_MARGIN;

        pl[cur ^ 1].numP = pl[cur ^ 1].numV = 0;
        for (p = 0; p < pl[cur].numP; p++) {
            ecPoly_t q, front, back, mid;

            q.n = MIN(pl[cur].count[p], EC_MAX_PPTS);
            Com_Memcpy(q.v, pl[cur].v + pl[cur].first[p], q.n * sizeof(ecVert_t));
            // (inside the stretch's ends by a margin: the chips taper to nothing there, and the V is closed;
            // past them where the stretch goes on in a neighbour, the notch being open to the very end)
            EC_Split(&q, e->dir, orgU + e->ua + (e->join[0] ? -EC_BACKSTOP_MARGIN : EC_BACKSTOP_MARGIN), &front, &back);
            EC_PolysAdd(&pl[cur ^ 1], back.v, back.n);  // before the stretch
            if (front.n < 3)
                continue;
            q = front;
            EC_Split(&q, e->dir, orgU + e->ub - (e->join[1] ? -EC_BACKSTOP_MARGIN : EC_BACKSTOP_MARGIN), &front, &mid);
            EC_PolysAdd(&pl[cur ^ 1], front.v, front.n);  // after it
            if (mid.n < 3)
                continue;
            EC_Split(&mid, t, orgT + wmax, &front, &back);
            EC_PolysAdd(&pl[cur ^ 1], front.v, front.n);  // past the cut
            if (back.n < 3)
                continue;
            q = back;
            EC_Split(&q, t, orgT - EC_BACKSTOP_MARGIN, &front, &back);
            EC_PolysAdd(&pl[cur ^ 1], back.v, back.n);  // beyond the edge line: another face of this plane
        }
        cur ^= 1;
    }

    for (p = 0; p < pl[cur].numP; p++) {
        ecPoly_t q;
        q.n = MIN(pl[cur].count[p], EC_MAX_PPTS);
        Com_Memcpy(q.v, pl[cur].v + pl[cur].first[p], q.n * sizeof(ecVert_t));
        EC_EmitPolyFan(b, &q, normal, EC_BACKSTOP_SINK);
    }
    EC_PolysFree(&pl[0]);
    EC_PolysFree(&pl[1]);
}

/*
=============================================================================
building, proving it sealed, safety nets
=============================================================================
*/

/*
The proof that a chip is sealed: the chipped world (cut faces and chamfers,
plain surfaces elsewhere) must have no open edge the plain world did not
have.  An edge is open when an odd number of triangles share it (a wall
standing on a floor's inner edge counts three, and is as open as it was).
An open edge the plain world had too is as it was; a new one still closes
when other open edges cover it, within EC_SEAL_LINE (T junctions, as the
map compiler leaves them).  Every stretch within reach of an open edge left
is dropped (left plain), and the chips are built again.
*/
#define EC_SEAL_PASSES 6

static byte* ec_redoSurf;  // what EC_BuildChips builds (again)
static byte* ec_redoEdge;
static byte* ec_redoCells;  // seal grid cells near what it built, when it did not build everything
#define EC_SEAL_LINE 0.0005f  // how far off an open edge may lie and still close another
#define EC_SEAL_CELL 16.0f
#define EC_SEAL_HASH (1 << 18)
#define EC_SEAL_MAXCOVER 2048
#define EC_SEAL_MAXLEN 16384.0f        // an open edge longer, or outside the world, is in no cell: it closes nothing, and is a leak
#define EC_SEAL_MAXENTRIES (16 << 20)  // grid entries in all; past it, edges are left out (more leaks, never fewer)

typedef struct {
    float a[3], b[3];
    int tag;  // surface << 1 | chamfer, of the last triangle counted on it
} ecOpen_t;

/*
Edge counts by exact vertex position, kept from one pass to the next: the
plain world's counts once, the chipped world's from them by taking the
rebuilt surfaces' plain triangles out and putting their new ones in.
*/
static struct {
    float (*pos)[3];
    int *posNext, *posHead;
    int numPos, maxPos, posHashSize;

    int *a, *b, *n, *plain, *tag;
    byte* used;
    int size, numUsed, curTag;
    qboolean ready, failed;
} ecz;

static unsigned EC_PosHash(const float* p) {
    const unsigned* u = (const unsigned*)p;
    return EC_Hash(u[0] ^ EC_Hash(u[1] ^ EC_Hash(u[2])));
}

static int EC_PosId(const float* p) {
    unsigned h = EC_PosHash(p) & (ecz.posHashSize - 1);
    int i;

    for (i = ecz.posHead[h]; i >= 0; i = ecz.posNext[i]) {
        if (ecz.pos[i][0] == p[0] && ecz.pos[i][1] == p[1] && ecz.pos[i][2] == p[2])
            return i;
    }
    if (ecz.numPos + 1 > ecz.maxPos) {
        int newMax = ecz.maxPos ? ecz.maxPos * 2 : 65536;
        float(*np)[3] = malloc(newMax * sizeof(*np));
        int* nn = malloc(newMax * sizeof(int));
        if (!np || !nn) {
            EC_FREE(np);
            EC_FREE(nn);
            ecz.failed = qtrue;
            return -1;
        }
        if (ecz.pos) {
            Com_Memcpy(np, ecz.pos, ecz.numPos * sizeof(*np));
            Com_Memcpy(nn, ecz.posNext, ecz.numPos * sizeof(int));
            free(ecz.pos);
            free(ecz.posNext);
        }
        ecz.pos = np;
        ecz.posNext = nn;
        ecz.maxPos = newMax;
    }
    VectorCopy(p, ecz.pos[ecz.numPos]);
    ecz.posNext[ecz.numPos] = ecz.posHead[h];
    ecz.posHead[h] = ecz.numPos;
    return ecz.numPos++;
}

static unsigned EC_EdgeSlot(int a, int b, int size) {
    return EC_Hash((unsigned)a * 2654435761U ^ EC_Hash((unsigned)b)) & (size - 1);
}

static qboolean EC_EdgeAlloc(int size) {
    ecz.a = malloc(size * sizeof(int));
    ecz.b = malloc(size * sizeof(int));
    ecz.n = calloc(size, sizeof(int));
    ecz.plain = calloc(size, sizeof(int));
    ecz.tag = malloc(size * sizeof(int));
    ecz.used = calloc(size, 1);
    ecz.size = size;
    return ecz.a && ecz.b && ecz.n && ecz.plain && ecz.tag && ecz.used;
}

static void EC_EdgeFreeTable(void) {
    EC_FREE(ecz.a);
    EC_FREE(ecz.b);
    EC_FREE(ecz.n);
    EC_FREE(ecz.plain);
    EC_FREE(ecz.tag);
    EC_FREE(ecz.used);
}

// twice the slots, every count kept
static void EC_EdgeGrow(void) {
    int *oa = ecz.a, *ob = ecz.b, *on = ecz.n, *op = ecz.plain, *ot = ecz.tag;
    byte* ou = ecz.used;
    int oldSize = ecz.size, i;

    if (!EC_EdgeAlloc(oldSize * 2)) {
        ecz.failed = qtrue;
        EC_EdgeFreeTable();
        ecz.a = oa, ecz.b = ob, ecz.n = on, ecz.plain = op, ecz.tag = ot, ecz.used = ou, ecz.size = oldSize;
        return;
    }
    for (i = 0; i < oldSize; i++) {
        unsigned h;
        if (!ou[i])
            continue;
        h = EC_EdgeSlot(oa[i], ob[i], ecz.size);
        while (ecz.used[h])
            h = (h + 1) & (ecz.size - 1);
        ecz.used[h] = 1;
        ecz.a[h] = oa[i];
        ecz.b[h] = ob[i];
        ecz.n[h] = on[i];
        ecz.plain[h] = op[i];
        ecz.tag[h] = ot[i];
    }
    free(oa);
    free(ob);
    free(on);
    free(op);
    free(ot);
    free(ou);
}

static void EC_CountEdge(int a, int b, int delta) {
    unsigned h;

    if (a < 0 || b < 0 || a == b)
        return;
    if (a > b) {
        int t = a;
        a = b;
        b = t;
    }
    if ((ecz.numUsed + 1) * 10 > ecz.size * 7)
        EC_EdgeGrow();
    if (ecz.failed)
        return;
    h = EC_EdgeSlot(a, b, ecz.size);
    while (ecz.used[h] && (ecz.a[h] != a || ecz.b[h] != b))
        h = (h + 1) & (ecz.size - 1);
    if (!ecz.used[h]) {
        ecz.used[h] = 1;
        ecz.a[h] = a;
        ecz.b[h] = b;
        ecz.n[h] = 0;
        ecz.plain[h] = 0;
        ecz.numUsed++;
    }
    ecz.n[h] += delta;
    if (delta > 0)
        ecz.tag[h] = ecz.curTag;
}

static void EC_CountTri(const float* p0, const float* p1, const float* p2, int a, int b, int c, int delta) {
    double e1[3], e2[3], e3[3], c2, l2;
    int k;

    // a triangle thinner than the line tolerance covers nothing (map compiler fillers, a chamfer where the
    // depth is zero): its edges lie along one line, where the cover closes them
    for (k = 0; k < 3; k++) {
        e1[k] = (double)p1[k] - p0[k];
        e2[k] = (double)p2[k] - p0[k];
        e3[k] = (double)p2[k] - p1[k];
    }
    c2 = 0.0;
    for (k = 0; k < 3; k++) {
        double x = e1[(k + 1) % 3] * e2[(k + 2) % 3] - e1[(k + 2) % 3] * e2[(k + 1) % 3];
        c2 += x * x;
    }
    l2 = MAX(MAX(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2], e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2]), e3[0] * e3[0] + e3[1] * e3[1] + e3[2] * e3[2]);
    if (c2 <= (double)EC_SEAL_LINE * EC_SEAL_LINE * l2)
        return;
    EC_CountEdge(a, b, delta);
    EC_CountEdge(b, c, delta);
    EC_CountEdge(c, a, delta);
}

static int* ecz_ids;
static int ecz_maxIds;

// a surface's own edges by vertex index pair (EC_SealSurface)
static int* ecl_key;
static int* ecl_n;
static int ecl_size;

// position ids of n vertices (stride in bytes), into ecz_ids
static qboolean EC_VertIds(const byte* xyz, int stride, int n) {
    int i;

    if (n > ecz_maxIds) {
        EC_FREE(ecz_ids);
        ecz_maxIds = MAX(n, 4096);
        ecz_ids = malloc(ecz_maxIds * sizeof(int));
        if (!ecz_ids) {
            ecz_maxIds = 0;
            ecz.failed = qtrue;
            return qfalse;
        }
    }
    for (i = 0; i < n; i++)
        ecz_ids[i] = EC_PosId((const float*)(xyz + i * stride));
    return qtrue;
}

static void EC_CountPlain(int s, int delta) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
    int i;

    if (!EC_VertIds((const byte*)cv->verts[0].xyz, sizeof(srfVert_t), cv->numVerts))
        return;
    ecz.curTag = s << 1;
    for (i = 0; i + 2 < cv->numIndexes; i += 3) {
        int i0 = cv->indexes[i], i1 = cv->indexes[i + 1], i2 = cv->indexes[i + 2];
        EC_CountTri(cv->verts[i0].xyz, cv->verts[i1].xyz, cv->verts[i2].xyz, ecz_ids[i0], ecz_ids[i1], ecz_ids[i2], delta);
    }
}

static void EC_SealFree(void) {
    EC_EdgeFreeTable();
    EC_FREE(ecz.pos);
    EC_FREE(ecz.posNext);
    EC_FREE(ecz.posHead);
    EC_FREE(ecz_ids);
    ecz_maxIds = 0;
    EC_FREE(ecl_key);
    EC_FREE(ecl_n);
    ecl_size = 0;
    Com_Memset(&ecz, 0, sizeof(ecz));
}

/*
A built surface's edges by its own vertex indexes first: the ones its own
triangles share an even number of times change no parity, only the others
go to the counts by position.
*/

static void EC_SealSurface(int s, int sign) {
    const ecBuild_t* b = &ec.builds[s];
    int i, size = 1;

    if (!ecz.ready || ecz.failed || !ec.surfOk[s] || !b->numIndexes)
        return;
    EC_CountPlain(s, -sign);

    while (size < b->numIndexes * 2)
        size <<= 1;
    if (size > ecl_size) {
        EC_FREE(ecl_key);
        EC_FREE(ecl_n);
        ecl_key = malloc(size * 2 * sizeof(int));
        ecl_n = malloc(size * sizeof(int));
        ecl_size = size;
        if (!ecl_key || !ecl_n) {
            ecl_size = 0;
            ecz.failed = qtrue;
            return;
        }
    }
    for (i = 0; i < size; i++)
        ecl_n[i] = 0;

    for (i = 0; i + 2 < b->numIndexes; i += 3) {
        const int* t = &b->indexes[i];
        double e1[3], e2[3], e3[3], c2 = 0.0, l2;
        int k;

        // thinner than the line tolerance: as in EC_CountTri
        for (k = 0; k < 3; k++) {
            e1[k] = (double)b->verts[t[1]].xyz[k] - b->verts[t[0]].xyz[k];
            e2[k] = (double)b->verts[t[2]].xyz[k] - b->verts[t[0]].xyz[k];
            e3[k] = (double)b->verts[t[2]].xyz[k] - b->verts[t[1]].xyz[k];
        }
        for (k = 0; k < 3; k++) {
            double x = e1[(k + 1) % 3] * e2[(k + 2) % 3] - e1[(k + 2) % 3] * e2[(k + 1) % 3];
            c2 += x * x;
        }
        l2 = MAX(MAX(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2], e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2]), e3[0] * e3[0] + e3[1] * e3[1] + e3[2] * e3[2]);
        if (c2 <= (double)EC_SEAL_LINE * EC_SEAL_LINE * l2)
            continue;
        for (k = 0; k < 3; k++) {
            int a = t[k], c = t[(k + 1) % 3];
            unsigned h;
            if (a > c) {
                int x = a;
                a = c;
                c = x;
            }
            h = EC_EdgeSlot(a, c, size);
            while (ecl_n[h] && (ecl_key[2 * h] != a || ecl_key[2 * h + 1] != c))
                h = (h + 1) & (size - 1);
            if (!ecl_n[h]) {
                ecl_key[2 * h] = a;
                ecl_key[2 * h + 1] = c;
                ecl_n[h] = (i >= b->numFaceIndexes) ? 2 : 1;  // which part last: the leak report's tag
                ecl_n[h] |= 4;  // count 1, in bits 2 and up
            } else {
                ecl_n[h] += 4;
            }
        }
    }

    for (i = 0; i < size; i++) {
        int a, c;
        if (!(ecl_n[i] & 4))
            continue;  // empty, or an even count
        a = EC_PosId(b->verts[ecl_key[2 * i]].xyz);
        c = EC_PosId(b->verts[ecl_key[2 * i + 1]].xyz);
        ecz.curTag = s << 1 | ((ecl_n[i] & 2) ? 1 : 0);
        EC_CountEdge(a, c, sign);
    }
}

// the counts of the chipped world as it is built now: the plain world's the first time, then kept by EC_BuildChips
static qboolean EC_CountChipped(void) {
    int s, i;

    if (!ecz.ready && !ecz.failed) {
        int numTris = 0, size = 1;

        for (s = 0; s < ec.w->numWorldSurfaces; s++) {
            if (ec.surfOk[s])
                numTris += ((srfBspSurface_t*)ec.w->surfaces[s].data)->numIndexes / 3;
        }
        ecz.posHashSize = 1;
        while (ecz.posHashSize < numTris * 4)
            ecz.posHashSize <<= 1;
        ecz.posHead = malloc(ecz.posHashSize * sizeof(int));
        while (size < numTris * 8)
            size <<= 1;
        if (!ecz.posHead || !EC_EdgeAlloc(size)) {
            ecz.failed = qtrue;
            return qfalse;
        }
        for (i = 0; i < ecz.posHashSize; i++)
            ecz.posHead[i] = -1;
        for (s = 0; s < ec.w->numWorldSurfaces; s++) {
            if (ec.surfOk[s])
                EC_CountPlain(s, 1);
        }
        for (i = 0; i < ecz.size; i++)
            ecz.plain[i] = ecz.n[i];
        ecz.ready = qtrue;
        for (s = 0; s < ec.w->numWorldSurfaces; s++)
            EC_SealSurface(s, 1);
    }
    return !ecz.failed;
}

// the part [t0, t1] of the edge a + t d (t in [0, 1]) that lies within EC_SEAL_LINE of the segment c0 c1; in double,
// as the distances are a thousand times below the coordinates
static qboolean EC_CoverInterval(const float* a, const vec3_t d, const float* c0, const float* c1, float* t0, float* t1) {
    double f[3], w[3], dd[3], f2, wf, df, r0[3], r1[3], qa, qb, qc, lo = 0.0, hi = 1.0, tol = EC_SEAL_LINE, m;
    int k;

    for (k = 0; k < 3; k++) {
        f[k] = (double)c1[k] - c0[k];
        w[k] = (double)a[k] - c0[k];
        dd[k] = d[k];
    }
    f2 = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
    if (f2 < 1e-12)
        return qfalse;
    wf = w[0] * f[0] + w[1] * f[1] + w[2] * f[2];
    df = dd[0] * f[0] + dd[1] * f[1] + dd[2] * f[2];

    // along c: wf + t df within [-tol |f|, f2 + tol |f|]
    m = tol * sqrt(f2);
    if (fabs(df) < 1e-12) {
        if (wf < -m || wf > f2 + m)
            return qfalse;
    } else {
        double ta = (-m - wf) / df, tb = (f2 + m - wf) / df;
        lo = MAX(lo, MIN(ta, tb));
        hi = MIN(hi, MAX(ta, tb));
    }

    // across c: |r0 + t r1|^2 <= tol^2
    for (k = 0; k < 3; k++) {
        r0[k] = w[k] - wf / f2 * f[k];
        r1[k] = dd[k] - df / f2 * f[k];
    }
    qa = r1[0] * r1[0] + r1[1] * r1[1] + r1[2] * r1[2];
    qb = 2.0 * (r0[0] * r1[0] + r0[1] * r1[1] + r0[2] * r1[2]);
    qc = r0[0] * r0[0] + r0[1] * r0[1] + r0[2] * r0[2] - tol * tol;
    if (qa < 1e-18) {
        if (qc > 0.0)
            return qfalse;
    } else {
        double disc = qb * qb - 4.0 * qa * qc, sq;
        if (disc < 0.0)
            return qfalse;
        sq = sqrt(disc);
        lo = MAX(lo, (-qb - sq) / (2.0 * qa));
        hi = MIN(hi, (-qb + sq) / (2.0 * qa));
    }
    if (hi <= lo)
        return qfalse;
    *t0 = (float)lo;
    *t1 = (float)hi;
    return qtrue;
}

/*
A grid of open edges in hashed cells: a long edge goes in by pieces no
longer than a cell, each in the few cells its box touches.
*/
static struct {
    int* head;
    int *next, *item;
    int num, max;
    int* seen;  // per open edge: the last edge it was a candidate for, + 1
} ecg;

// pieces no longer than a cell; none for an edge too long or not in the world
static int EC_SealPieces(const float* a, const float* b, const vec3_t d) {
    float len = VectorLength(d);
    int k;

    for (k = 0; k < 3; k++) {
        if (!(fabs(a[k]) <= MAX_WORLD_COORD) || !(fabs(b[k]) <= MAX_WORLD_COORD))
            return 0;
    }
    if (!(len <= EC_SEAL_MAXLEN))
        return 0;
    return (int)(len / EC_SEAL_CELL) + 1;
}

#define EC_CELL_HASH(x, y, z) (EC_Hash((unsigned)(x) * 73856093U ^ (unsigned)(y) * 19349663U ^ (unsigned)(z) * 83492791U) & (EC_SEAL_HASH - 1))

// runs the code after the ends for every cell the edge touches (pieces may repeat a cell)
#define EC_FOR_CELLS(pa, pb, ...)                                                                              \
    do {                                                                                                         \
        vec3_t d_;                                                                                               \
        int np_, p_, k_, lo_[3], hi_[3], x_, y_, z_;                                                             \
        VectorSubtract(pb, pa, d_);                                                                              \
        np_ = EC_SealPieces(pa, pb, d_);                                                                         \
        for (p_ = 0; p_ < np_; p_++) {                                                                           \
            for (k_ = 0; k_ < 3; k_++) {                                                                         \
                float c0_ = pa[k_] + d_[k_] * (float)p_ / (float)np_, c1_ = pa[k_] + d_[k_] * (float)(p_ + 1) / (float)np_; \
                lo_[k_] = (int)floor((MIN(c0_, c1_) - 0.01f) / EC_SEAL_CELL);                                     \
                hi_[k_] = (int)floor((MAX(c0_, c1_) + 0.01f) / EC_SEAL_CELL);                                     \
            }                                                                                                    \
            for (x_ = lo_[0]; x_ <= hi_[0]; x_++)                                                                \
                for (y_ = lo_[1]; y_ <= hi_[1]; y_++)                                                            \
                    for (z_ = lo_[2]; z_ <= hi_[2]; z_++) {                                                      \
                        unsigned cell = EC_CELL_HASH(x_, y_, z_);                                                \
                        __VA_ARGS__;                                                                                    \
                    }                                                                                            \
        }                                                                                                        \
    } while (0)

static void EC_GridAdd(unsigned cell, int item) {
    if (ecg.num >= EC_SEAL_MAXENTRIES)
        return;
    if (ecg.num + 1 > ecg.max) {
        int newMax = ecg.max ? ecg.max * 2 : 65536;
        int* nn = malloc(newMax * sizeof(int));
        int* ni = malloc(newMax * sizeof(int));
        if (!nn || !ni) {
            EC_FREE(nn);
            EC_FREE(ni);
            return;
        }
        if (ecg.next) {
            Com_Memcpy(nn, ecg.next, ecg.num * sizeof(int));
            Com_Memcpy(ni, ecg.item, ecg.num * sizeof(int));
            free(ecg.next);
            free(ecg.item);
        }
        ecg.next = nn;
        ecg.item = ni;
        ecg.max = newMax;
    }
    ecg.next[ecg.num] = ecg.head[cell];
    ecg.item[ecg.num] = item;
    ecg.head[cell] = ecg.num++;
}

// the open edges: the new ones first (*numNew), then the ones the plain world had; all in the grid
static int EC_OpenList(ecOpen_t** open, int* maxOpen, int* numNew) {
    int numOpen = 0, i, j, h;

    *numNew = 0;
    for (j = 0; j < 2; j++) {
        for (h = 0; h < ecz.size; h++) {
            ecOpen_t* o;
            qboolean isNew;

            if (!ecz.used[h])
                continue;
            isNew = (ecz.n[h] & 1) && !(ecz.plain[h] & 1);
            if (j == 0 ? !isNew : (isNew || !((ecz.n[h] | ecz.plain[h]) & 1)))
                continue;
            EC_GROW(*open, numOpen, *maxOpen, 1);
            o = &(*open)[numOpen++];
            VectorCopy(ecz.pos[ecz.a[h]], o->a);
            VectorCopy(ecz.pos[ecz.b[h]], o->b);
            o->tag = ecz.tag[h];
        }
        if (j == 0)
            *numNew = numOpen;
    }

    ecg.head = malloc(EC_SEAL_HASH * sizeof(int));
    ecg.num = 0;
    if (!ecg.head)
        return -1;
    for (i = 0; i < EC_SEAL_HASH; i++)
        ecg.head[i] = -1;
    ecg.seen = calloc(numOpen + 1, sizeof(int));
    if (!ecg.seen) {
        EC_FREE(ecg.head);
        return -1;
    }
    for (i = 0; i < numOpen; i++)
        EC_FOR_CELLS((*open)[i].a, (*open)[i].b, EC_GridAdd(cell, i));
    return numOpen;
}

static void EC_GridFree(void) {
    EC_FREE(ecg.head);
    EC_FREE(ecg.next);
    EC_FREE(ecg.item);
    EC_FREE(ecg.seen);
    ecg.num = ecg.max = 0;
}

// squared distance between the segments p0 p1 and q0 q1
static float EC_SegSegDist2(const vec3_t p0, const vec3_t p1, const vec3_t q0, const vec3_t q1) {
    vec3_t d1, d2, r, c1, c2, w;
    float a, e, f, s = 0.0f, t = 0.0f, b, c, den;

    VectorSubtract(p1, p0, d1);
    VectorSubtract(q1, q0, d2);
    VectorSubtract(p0, q0, r);
    a = DotProduct(d1, d1);
    e = DotProduct(d2, d2);
    f = DotProduct(d2, r);
    if (a < 1e-8f && e < 1e-8f)
        return DotProduct(r, r);
    if (a < 1e-8f) {
        t = Com_Clamp(0.0f, 1.0f, f / e);
    } else {
        c = DotProduct(d1, r);
        if (e < 1e-8f) {
            s = Com_Clamp(0.0f, 1.0f, -c / a);
        } else {
            b = DotProduct(d1, d2);
            den = a * e - b * b;
            s = (den > 1e-8f) ? Com_Clamp(0.0f, 1.0f, (b * f - c * e) / den) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = Com_Clamp(0.0f, 1.0f, -c / a);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = Com_Clamp(0.0f, 1.0f, (b - c) / a);
            }
        }
    }
    VectorMA(p0, s, d1, c1);
    VectorMA(q0, t, d2, c2);
    VectorSubtract(c1, c2, w);
    return DotProduct(w, w);
}

// returns how many stretches it dropped (drop) or how many leaks it found
static int EC_Seal(qboolean drop) {
    static ecOpen_t* open;
    static int maxOpen;
    static int pass;
    int numNew = 0, numOpen = 0, numOld = 0, i, j, numLeaks = 0, numDropped = 0;
    char* dump = NULL;
    int dumpLen = 0, dumpMax = (r_edgeChipDebug->integer & 1) ? 4 << 20 : 0;

    if (!EC_CountChipped()) {
        // (never seen) out of memory: nothing proves sealed
        for (j = 0; j < ec.numEdges; j++) {
            if (drop && !ec.edges[j].dropped) {
                ec.edges[j].dropped = 1;
                numDropped++;
            }
        }
        return drop ? numDropped : 1;
    }

    numOpen = EC_OpenList(&open, &maxOpen, &numNew);
    if (numOpen < 0)
        return 0;
    numOld = numOpen - numNew;

    for (i = 0; i < numNew; i++) {
        const ecOpen_t* E = &open[i];
        static float iv[EC_SEAL_MAXCOVER][2];
        vec3_t d, mid;
        float len2, len, at;
        int numIv = 0, k;

        VectorSubtract(E->b, E->a, d);
        len2 = DotProduct(d, d);
        if (len2 < 1e-10f)
            continue;
        len = sqrt(len2);
        if (ec_redoCells) {
            // away from all that was built again: as the last pass found it (closed, or a leak no stretch reaches)
            qboolean isNear = qfalse;
            EC_FOR_CELLS(E->a, E->b, isNear |= ec_redoCells[cell]);
            if (!isNear)
                continue;
        }
        EC_FOR_CELLS(E->a, E->b, {
            int n;
            for (n = ecg.head[cell]; n >= 0 && numIv < EC_SEAL_MAXCOVER; n = ecg.next[n]) {
                int it = ecg.item[n];
                if (it == i || ecg.seen[it] == i + 1)
                    continue;  // a piece in more than one cell is one candidate
                ecg.seen[it] = i + 1;
                if (EC_CoverInterval(E->a, d, open[it].a, open[it].b, &iv[numIv][0], &iv[numIv][1]))
                    numIv++;
            }
        });
        qsort(iv, numIv, sizeof(iv[0]), EC_IntervalCmp);
        for (k = 0, at = 0.0f; k < numIv && iv[k][0] * len <= at * len + 0.001f; k++)
            at = MAX(at, iv[k][1]);
        if ((1.0f - at) * len <= 0.001f)
            continue;  // closed

        // a leak: the stretches within reach of it
        numLeaks++;
        if (dump || (dumpMax && (dump = malloc(dumpMax)) != NULL)) {
            if (dumpLen < dumpMax - 256)
                dumpLen += Com_sprintf(dump + dumpLen, dumpMax - dumpLen, "%d %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %d\n", E->tag >> 1, E->tag & 1, E->a[0], E->a[1],
                                       E->a[2], E->b[0], E->b[1], E->b[2], at, numIv);
        }
        VectorAdd(E->a, E->b, mid);
        VectorScale(mid, 0.5f, mid);
        for (j = 0, k = 0; j < ec.numEdges; j++) {
            ecEdge_t* e = &ec.edges[j];
            vec3_t sa, sb;
            float r2, reach = MAX(e->vmax[0], e->vmax[1]) + 4.0f;

            if (e->dropped == 1)
                continue;
            VectorMA(e->org, e->ua - 2.0f, e->dir, sa);
            VectorMA(e->org, e->ub + 2.0f, e->dir, sb);
            {
                // far apart by their middles
                vec3_t ms;
                VectorAdd(sa, sb, ms);
                VectorScale(ms, 0.5f, ms);
                if (Distance(ms, mid) > 0.5f * (len + e->ub - e->ua + 4.0f) + reach)
                    continue;
            }
            r2 = EC_SegSegDist2(E->a, E->b, sa, sb);
            if (r2 > reach * reach)
                continue;
            k++;
            if (dump && dumpLen < dumpMax - 256)
                dumpLen += Com_sprintf(dump + dumpLen, dumpMax - dumpLen, "  near %d u %.3f..%.3f r %.3f vmax %.2f %.2f\n", j, e->ua, e->ub, sqrt(r2), e->vmax[0],
                                       e->vmax[1]);
            if (drop && !e->dropped) {
                e->dropped = 2;  // this pass
                numDropped++;
            }
        }
        if (!k) {
            ec.numLeaksUnplaced++;
            if (r_edgeChipDebug->integer & 1)
                ri.Printf(PRINT_ALL, "edgechip: open edge %.2f long at %.1f %.1f %.1f, no stretch near\n", len, mid[0], mid[1], mid[2]);
        }
    }
    // built again next pass, with what they reach
    for (j = 0; j < ec.numEdges; j++) {
        if (ec.edges[j].dropped == 2) {
            ec.edges[j].dropped = 1;
            ec_redoEdge[j] = 1;
        }
    }

    EC_GridFree();
    if (dump) {
        char name[MAX_QPATH];
        Com_sprintf(name, sizeof(name), "edgechip/%s_leaks%d.txt", ec.w->baseName, pass);
        ri.FS_WriteFile(name, dump, dumpLen);
        free(dump);
    }
    pass++;
    if (r_edgeChipDebug->integer & 1)
        ri.Printf(PRINT_ALL, "edgechip: seal check: %d open edges as the plain world had them, %d new, %d leaks, %d stretches dropped\n", numOld, numNew, numLeaks,
                  numDropped);
    return drop ? numDropped : numLeaks;
}

/*
Closed is not yet watertight: an open edge the cover closes is a T junction
(the cut line of a face against the row of a chamfer, a face against a plain
neighbour), and the rasterizer leaves pinholes along those.  Each such edge
gets the vertices that lie on it, at their exact positions, so that every
edge meets edges with the same ends.  A plain surface that needs it is built
as it is, with the vertices added.
*/
typedef struct {
    int surf, tri, k;  // edge k of the triangle: corner k to corner k + 1
    float t;
    vec3_t p;
} ecTSplit_t;

static int EC_TSplitCmp(const void* a, const void* b) {
    const ecTSplit_t* x = a;
    const ecTSplit_t* y = b;
    if (x->surf != y->surf)
        return x->surf - y->surf;
    if (x->tri != y->tri)
        return x->tri - y->tri;
    if (x->k != y->k)
        return x->k - y->k;
    return (x->t < y->t) ? -1 : (x->t > y->t) ? 1 : 0;
}

// the triangle of a surface as it is drawn now with the edge a b: its index and which edge, with t running from a or from b
static qboolean EC_FindEdgeTri(int s, const float* a, const float* b, int* tri, int* k, qboolean* reversed) {
    const ecBuild_t* bd = &ec.builds[s];
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
    int n = bd->numIndexes ? bd->numIndexes : cv->numIndexes, i, j;

    for (i = 0; i + 2 < n; i += 3) {
        for (j = 0; j < 3; j++) {
            const float *p, *q;
            if (bd->numIndexes) {
                p = bd->verts[bd->indexes[i + j]].xyz;
                q = bd->verts[bd->indexes[i + (j + 1) % 3]].xyz;
            } else {
                p = cv->verts[cv->indexes[i + j]].xyz;
                q = cv->verts[cv->indexes[i + (j + 1) % 3]].xyz;
            }
            if ((VectorCompare(p, a) && VectorCompare(q, b)) || (VectorCompare(p, b) && VectorCompare(q, a))) {
                *tri = i / 3;
                *k = j;
                *reversed = !VectorCompare(p, a);
                return qtrue;
            }
        }
    }
    return qfalse;
}

// a plain surface becomes a build of its own triangles, in the same order
static void EC_BuildPlain(int s) {
    const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
    ecBuild_t* b = &ec.builds[s];
    int* map = malloc(MAX(cv->numVerts, 1) * sizeof(int));
    int i;

    if (!map)
        return;
    for (i = 0; i < cv->numVerts; i++) {
        ecVert_t v;
        vec3_t n;
        EC_UnpackVert(&cv->verts[i], &v);
        R_VaoUnpackNormal(n, (int16_t*)cv->verts[i].normal);
        map[i] = EC_BuildVert(b, &v, n, 1.0f);
    }
    for (i = 0; i < cv->numIndexes; i++) {
        EC_GROW(b->indexes, b->numIndexes, b->maxIndexes, 1);
        b->indexes[b->numIndexes++] = map[cv->indexes[i]];
    }
    b->numFaceIndexes = b->numIndexes;
    free(map);
}

static void EC_Conform(void) {
    static ecOpen_t* open;
    static int maxOpen;
    ecTSplit_t* sp = NULL;
    int numSp = 0, maxSp = 0, numOpen, numNew, i, j, numEdges = 0, numPlain = 0, numLost = 0;

    if (!ecz.ready || ecz.failed)
        return;
    numOpen = EC_OpenList(&open, &maxOpen, &numNew);
    if (numOpen < 0)
        return;

    for (i = 0; i < numNew; i++) {
        const ecOpen_t* E = &open[i];
        vec3_t d;
        float len2, len;
        int first = numSp, s, tri, k;
        qboolean reversed;

        VectorSubtract(E->b, E->a, d);
        len2 = DotProduct(d, d);
        if (len2 < 1e-10f)
            continue;
        len = sqrt(len2);

        // the ends of the other open edges along it
        EC_FOR_CELLS(E->a, E->b, {
            int n, c;
            for (n = ecg.head[cell]; n >= 0; n = ecg.next[n]) {
                const ecOpen_t* C = &open[ecg.item[n]];
                if (ecg.item[n] == i)
                    continue;
                for (c = 0; c < 2; c++) {
                    const float* q = c ? C->b : C->a;
                    float t;
                    int m;

                    // q on the edge, within the line tolerance (in double, as in the cover)
                    {
                        double w[3], tt, r2 = 0.0;
                        for (m = 0; m < 3; m++)
                            w[m] = (double)q[m] - E->a[m];
                        tt = (w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / len2;
                        for (m = 0; m < 3; m++)
                            r2 += (w[m] - tt * d[m]) * (w[m] - tt * d[m]);
                        if (r2 > (double)EC_SEAL_LINE * EC_SEAL_LINE)
                            continue;
                        t = (float)tt;
                    }
                    if (t * len < 0.002f || (1.0f - t) * len < 0.002f)
                        continue;
                    for (m = first; m < numSp && !VectorCompare(sp[m].p, q); m++)
                        ;
                    if (m < numSp)
                        continue;
                    EC_GROW(sp, numSp, maxSp, 1);
                    if (!sp)
                        return;
                    VectorCopy(q, sp[numSp].p);
                    sp[numSp].t = t;
                    numSp++;
                }
            }
        });
        if (numSp == first)
            continue;

        // the triangle it belongs to
        s = E->tag >> 1;
        if (!EC_FindEdgeTri(s, E->a, E->b, &tri, &k, &reversed)) {
            for (s = 0; s < ec.w->numWorldSurfaces; s++) {
                const msurface_t* surf = &ec.w->surfaces[s];
                vec3_t lo, hi;
                if (!ec.surfOk[s])
                    continue;
                VectorSet(lo, surf->cullinfo.bounds[0][0] - 0.01f, surf->cullinfo.bounds[0][1] - 0.01f, surf->cullinfo.bounds[0][2] - 0.01f);
                VectorSet(hi, surf->cullinfo.bounds[1][0] + 0.01f, surf->cullinfo.bounds[1][1] + 0.01f, surf->cullinfo.bounds[1][2] + 0.01f);
                if (!EC_BoxesTouch(E->a, E->a, lo, hi) || !EC_BoxesTouch(E->b, E->b, lo, hi))
                    continue;
                if (EC_FindEdgeTri(s, E->a, E->b, &tri, &k, &reversed))
                    break;
            }
            if (s == ec.w->numWorldSurfaces) {
                numSp = first;
                numLost++;
                continue;
            }
        }
        for (j = first; j < numSp; j++) {
            sp[j].surf = s;
            sp[j].tri = tri;
            sp[j].k = k;
            if (reversed)
                sp[j].t = 1.0f - sp[j].t;
        }
        numEdges++;
    }
    EC_GridFree();
    if (!numSp) {
        EC_FREE(sp);
        return;
    }

    // split the triangles: one edge with points fans from the corner across, more from the middle
    qsort(sp, numSp, sizeof(*sp), EC_TSplitCmp);
    for (i = 0; i < numSp;) {
        int s = sp[i].surf, first = i, nOld, *old, t, numFaceNew = 0;
        ecBuild_t* b = &ec.builds[s];

        while (i < numSp && sp[i].surf == s)
            i++;
        if (!b->numIndexes) {
            EC_BuildPlain(s);
            numPlain++;
        }
        nOld = b->numIndexes;
        old = b->indexes;
        b->indexes = NULL;
        b->numIndexes = b->maxIndexes = 0;

        for (t = 0, j = first; t * 3 < nOld; t++) {
            int c[3] = {old[3 * t], old[3 * t + 1], old[3 * t + 2]};
            int loop[3 * EC_MAX_PPTS], nl = 0, e, edgesSplit = 0, lastK = -1, start = 0, m;

            if (j >= i || sp[j].tri != t) {
                EC_BuildTri(b, c[0], c[1], c[2]);
                if (3 * t < b->numFaceIndexes)
                    numFaceNew = b->numIndexes;
                continue;
            }
            for (e = 0; e < 3; e++) {
                srfVert_t va = b->verts[c[e]], vb = b->verts[c[(e + 1) % 3]];
                float sa = b->shade[c[e]], sb = b->shade[c[(e + 1) % 3]];
                vec3_t n;

                loop[nl++] = c[e];
                R_VaoUnpackNormal(n, va.normal);
                for (; j < i && sp[j].tri == t && sp[j].k == e && nl < (int)ARRAY_LEN(loop) - 4; j++) {
                    ecVert_t A, B, P;
                    EC_UnpackVert(&va, &A);
                    EC_UnpackVert(&vb, &B);
                    EC_LerpVert(&A, &B, sp[j].t, &P);
                    VectorCopy(sp[j].p, P.xyz);
                    loop[nl++] = EC_BuildVert(b, &P, n, sa + sp[j].t * (sb - sa));
                    if (lastK != e)
                        edgesSplit++;
                    lastK = e;
                }
            }
            while (j < i && sp[j].tri == t)
                j++;  // (never seen) past the loop's room

            if (edgesSplit == 1) {
                // from the corner across the split edge
                int apex = (lastK + 2) % 3;
                for (start = 0; loop[start] != c[apex]; start++)
                    ;
                for (m = 1; m + 1 < nl; m++)
                    EC_BuildTri(b, c[apex], loop[(start + m) % nl], loop[(start + m + 1) % nl]);
            } else {
                // from the middle of the triangle
                ecVert_t A, B, C, M;
                vec3_t n;
                int im;
                srfVert_t v0 = b->verts[c[0]], v1 = b->verts[c[1]], v2 = b->verts[c[2]];
                float sh = (b->shade[c[0]] + b->shade[c[1]] + b->shade[c[2]]) / 3.0f;

                EC_UnpackVert(&v0, &A);
                EC_UnpackVert(&v1, &B);
                EC_UnpackVert(&v2, &C);
                EC_LerpVert(&A, &B, 0.5f, &M);
                EC_LerpVert(&M, &C, 1.0f / 3.0f, &M);
                R_VaoUnpackNormal(n, v0.normal);
                im = EC_BuildVert(b, &M, n, sh);
                for (m = 0; m < nl; m++)
                    EC_BuildTri(b, im, loop[m], loop[(m + 1) % nl]);
            }
            if (3 * t < b->numFaceIndexes)
                numFaceNew = b->numIndexes;
        }
        b->numFaceIndexes = numFaceNew;
        free(old);
    }
    if (r_edgeChipDebug->integer & 1)
        ri.Printf(PRINT_ALL, "edgechip: %d T junction edges split at %d points (%d plain surfaces built for it, %d edges not found)\n", numEdges, numSp, numPlain, numLost);
    ec.numConformed = numSp;
    EC_FREE(sp);
}

static int* ec_surfStats;  // per surface: cuts left whole, polygons rejoined

/*
What a change to the marked stretches reaches: the surfaces they cut, the
stretches cutting those surfaces (their chamfers close against the cut
lines), and so on.  Nothing outside changes when only these are built again.
*/
static int EC_RedoClosure(void) {
    int s, i, changed = 1, num = 0;

    while (changed) {
        changed = 0;
        for (s = 0; s < ec.w->numsurfaces; s++) {
            int any = ec_redoSurf[s];

            for (i = 0; i < ec.surfNumBands[s] && !any; i++)
                any = ec_redoEdge[ec.bandEdge[ec.surfFirstBand[s] + i] >> 1];
            if (!any)
                continue;
            if (!ec_redoSurf[s]) {
                ec_redoSurf[s] = 1;
                changed = 1;
            }
            for (i = 0; i < ec.surfNumBands[s]; i++) {
                int e = ec.bandEdge[ec.surfFirstBand[s] + i] >> 1;
                if (!ec_redoEdge[e]) {
                    ec_redoEdge[e] = 1;
                    changed = 1;
                }
            }
        }
    }
    for (s = 0; s < ec.w->numsurfaces; s++)
        num += ec_redoSurf[s];
    return num;
}

static void EC_SealSurface(int s, int sign);

// builds the marked surfaces and stretches again (all of them the first time)
static void EC_BuildChips(void) {
    int s, i, n;

    for (s = 0; s < ec.w->numsurfaces; s++) {
        if (!ec_redoSurf[s])
            continue;
        EC_SealSurface(s, -1);
        EC_BuildFree(&ec.builds[s]);
    }
    for (i = 0, n = 0; i < ec.numSegs; i++) {
        if (!ec_redoEdge[ec.segs[i].edge])
            ec.segs[n++] = ec.segs[i];
    }
    ec.numSegs = n;
    for (i = 0; i < ec.numEdges; i++) {
        if (ec_redoEdge[i]) {
            ec.edges[i].stripSurf = -1;
            ec.edges[i].stripKind = 0;
        }
    }

    // cut the faces
    for (s = 0; s < ec.w->numsurfaces; s++) {
        srfBspSurface_t* cv;
        ecPolys_t polys[2];
        int cur = 0, cut = 0, failed0 = ec.numCutFailed, rejoined0 = ec.numTJunctionPolys;
        vec3_t normal;

        if (!ec.surfNumBands[s] || !ec_redoSurf[s])
            continue;
        ec_surfStats[2 * s] = ec_surfStats[2 * s + 1] = 0;
        for (i = 0; i < ec.surfNumBands[s]; i++) {
            if (!ec.edges[ec.bandEdge[ec.surfFirstBand[s] + i] >> 1].dropped)
                cut++;
        }
        if (!cut)
            continue;

        cv = (srfBspSurface_t*)ec.w->surfaces[s].data;
        Com_Memset(polys, 0, sizeof(polys));
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            ecVert_t v[3];
            int k;
            for (k = 0; k < 3; k++)
                EC_UnpackVert(&cv->verts[cv->indexes[i + k]], &v[k]);
            EC_PolysAdd(&polys[0], v, 3);
        }

        for (i = 0; i < ec.surfNumBands[s]; i++) {
            int band = ec.bandEdge[ec.surfFirstBand[s] + i];

            if (ec.edges[band >> 1].dropped)
                continue;
            polys[cur ^ 1].numP = polys[cur ^ 1].numV = 0;
            EC_ClipBand(&polys[cur], &polys[cur ^ 1], band >> 1, band & 1, s);
            cur ^= 1;
        }

        VectorCopy(cv->cullPlane.normal, normal);
        EC_EmitFaces(&polys[cur], &ec.builds[s], normal);

        EC_PolysFree(&polys[0]);
        EC_PolysFree(&polys[1]);
        ec.builds[s].numFaceIndexes = ec.builds[s].numIndexes;
        ec_surfStats[2 * s] = ec.numCutFailed - failed0;
        ec_surfStats[2 * s + 1] = ec.numTJunctionPolys - rejoined0;
    }

    // close the gaps
    if (ec.numSegs)
        qsort(ec.segs, ec.numSegs, sizeof(*ec.segs), EC_SegCmp);
    for (i = 0; i < ec.numSegs;) {
        int firstSeg[2] = {0, 0}, numSeg[2] = {0, 0};
        int edge = ec.segs[i].edge;

        while (i < ec.numSegs && ec.segs[i].edge == edge) {
            int side = ec.segs[i].side;
            if (!numSeg[side])
                firstSeg[side] = i;
            numSeg[side]++;
            i++;
        }
        if (ec_redoEdge[edge])
            EC_BuildStrip(edge, firstSeg, numSeg);
    }

    for (s = 0; s < ec.w->numsurfaces; s++) {
        if (ec_redoSurf[s])
            EC_SealSurface(s, 1);
    }

    // where the seal check must look again: around every surface built again, as deep as a chip goes
    if (ec_redoCells) {
        Com_Memset(ec_redoCells, 0, EC_SEAL_HASH);
        for (s = 0; s < ec.w->numsurfaces; s++) {
            const msurface_t* surf = &ec.w->surfaces[s];
            vec3_t pa, pb;
            int k, lo[3], hi[3], x, y, z;

            if (!ec_redoSurf[s])
                continue;
            for (k = 0; k < 3; k++) {
                pa[k] = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, surf->cullinfo.bounds[0][k] - 10.0f * MAX(ec.depthScale, 1.0f));
                pb[k] = Com_Clamp(-MAX_WORLD_COORD, MAX_WORLD_COORD, surf->cullinfo.bounds[1][k] + 10.0f * MAX(ec.depthScale, 1.0f));
                lo[k] = (int)floor(pa[k] / EC_SEAL_CELL);
                hi[k] = (int)floor(pb[k] / EC_SEAL_CELL);
            }
            if ((double)(hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1) > EC_SEAL_HASH || !(pa[0] <= pb[0] && pa[1] <= pb[1] && pa[2] <= pb[2])) {
                // a surface over more cells than the grid has: every cell
                Com_Memset(ec_redoCells, 1, EC_SEAL_HASH);
                break;
            }
            for (x = lo[0]; x <= hi[0]; x++)
                for (y = lo[1]; y <= hi[1]; y++)
                    for (z = lo[2]; z <= hi[2]; z++)
                        ec_redoCells[EC_CELL_HASH(x, y, z)] = 1;
        }
    }
    Com_Memset(ec_redoSurf, 0, ec.w->numsurfaces);
    Com_Memset(ec_redoEdge, 0, ec.numEdges);
}

// the hulls, in the chamfer range of their surface (drawn for a neighbour too)
static void EC_BuildHulls(void) {
    ecWinding_t* w = ec_hullW;
    int* ws = ec_hullWs;
    int b, i, k;

    if (!ec_hullSurf)
        return;
    for (b = 0; b < ec.numBrushes; b++) {
        int s = ec_hullSurf[b], n;
        msurface_t* surf;
        const srfBspSurface_t* cv;
        vec2_t lm = {0.0f, 0.0f};

        if (s < 0)
            continue;
        n = EC_HullSides(b, w, ARRAY_LEN(ec_hullW), ws);
        if (n < 4)
            continue;
        if (!ec.builds[s].numIndexes)
            EC_BuildPlain(s);
        if (!ec.builds[s].numIndexes)
            continue;
        surf = &ec.w->surfaces[s];
        cv = (const srfBspSurface_t*)surf->data;
        // one lightmap texel of the surface for all of it: its own texels stop at its edges
        for (i = 0; i < cv->numVerts; i++) {
            lm[0] += cv->verts[i].lightmap[0] / cv->numVerts;
            lm[1] += cv->verts[i].lightmap[1] / cv->numVerts;
        }

        for (k = 0; k < n; k++) {
            const ecSide_t* side = &ec.bsides[ws[k]];
            vec3_t p[EC_MAX_WPTS];
            int m;

            for (m = 0; m < w[k].n; m++) {
                VectorSet(p[m], w[k].p[m][0], w[k].p[m][1], w[k].p[m][2]);
                AddPointToBounds(p[m], surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]);
            }
            for (m = 1; m + 1 < w[k].n; m++)
                EC_HullTri(s, p[0], p[m], p[m + 1], side->normal, p[0], lm);
            ec.numHullTris += w[k].n - 2;
        }
        ec.numHulls++;

        // the hull's bounds count for culling: it is drawn with this surface
        if (surf->cullinfo.type & CULLINFO_SPHERE) {
            vec3_t c;
            VectorAdd(surf->cullinfo.bounds[0], surf->cullinfo.bounds[1], c);
            VectorScale(c, 0.5f, surf->cullinfo.localOrigin);
            surf->cullinfo.radius = Distance(surf->cullinfo.bounds[0], surf->cullinfo.localOrigin);
        }
        // and with the chipped surfaces next to it
        if (ec_hullPartner[b] >= 0 && ec_hullPartner[b] != s) {
            EC_GROW(ec.pairs, ec.numPairs, ec.maxPairs, 4);
            ec.pairs[ec.numPairs++] = s;
            ec.pairs[ec.numPairs++] = ec_hullPartner[b];
            ec.pairs[ec.numPairs++] = ec_hullPartner[b];
            ec.pairs[ec.numPairs++] = s;
        }
    }
}

static void EC_SafetyNets(void) {
    int s, e;

    if (!r_edgeChipSafety->integer)
        return;
    ec_safety = 1;
    for (s = 0; s < ec.w->numsurfaces; s++) {
        if (ec.builds[s].numIndexes)
            EC_FaceBackstop(s, &ec.builds[s], ((srfBspSurface_t*)ec.w->surfaces[s].data)->cullPlane.normal);
    }
    ec_safety = 2;
    for (e = 0; e < ec.numEdges; e++) {
        if (!ec.edges[e].dropped && ec.edges[e].stripSurf >= 0)
            EC_StripBackstop(&ec.edges[e], ec.edges[e].stripSurf);
    }
    for (s = 0; s < ec.w->numsurfaces; s++)
        ec.builds[s].hullFrom = ec.builds[s].numSafe[1];
    EC_BuildHulls();
    ec_safety = 0;
}

/*
The audit (r_edgeChipDebug 16), at load, over every triangle the chips
added or rebuilt (cut faces, chamfers, sunk faces, Vs, inner hulls):
- uv (chamfers, Vs, hulls): its texture mapping stretched or squeezed more
  than 3 times against its surface's own, over more than 16 units of it: a
  smear, the streaks of FX-58 (a chamfer's few units of projected face
  texture are not);
- outside (all but the cut faces): its centre in no solid brush (0.1 unit
  tolerance): it stands in open space, past the brush it came from;
- unhidden (all but the cut faces): its centre only in brushes that cannot
  hide it (a sky side, see-through sides, nodraw sides open to the map), so
  it covers the sky or shows through.
The cut faces are pieces of the map's own faces, where they were, with
their texture; the sunk faces are copies of them, texture included: what
they could flag is the map's (faces of nonsolid brushes, surfaces mapped
unevenly), so they are left out of uv, and the cut faces of outside.
One line per map ("edgechip audit: ..."), the first 8 of each check with where.
r_edgeChipDebug 32 builds the hulls as they were before FX-58, to check the
audit still finds them.
*/
#define EC_AUDIT_KINDS 5
#define EC_AUDIT_STRETCH 3.0f
#define EC_AUDIT_RUN 16.0f
static const char* const ec_auditKind[EC_AUDIT_KINDS] = {"face", "chamfer", "sunk face", "V", "hull"};

/*
The texture's scale along the triangle's plane: largest and smallest st change per world unit, and the
triangle's width along the direction of each (how far a smear or a squeeze runs), when ext is given.
*/
static qboolean EC_StScale(const float* p0, const float* p1, const float* p2, const float* t0, const float* t1, const float* t2, float* smax, float* smin,
                           float ext[2]) {
    vec3_t e1, e2, n, u, v;
    float x1, x2, y2, cx[2], cy[2], a, b, c, tr, det, disc;
    int k;

    VectorSubtract(p1, p0, e1);
    VectorSubtract(p2, p0, e2);
    CrossProduct(e1, e2, n);
    x1 = VectorLength(e1);
    if (x1 < 1e-3f || VectorLength(n) < 1e-3f)
        return qfalse;
    VectorScale(e1, 1.0f / x1, u);
    CrossProduct(n, u, v);
    VectorNormalize(v);
    x2 = DotProduct(e2, u);
    y2 = DotProduct(e2, v);
    if (fabs(y2) < 1e-3f)
        return qfalse;
    for (k = 0; k < 2; k++) {
        float d1 = t1[k] - t0[k], d2 = t2[k] - t0[k];
        cx[k] = d1 / x1;
        cy[k] = (d2 - d1 * x2 / x1) / y2;
    }
    // singular values of [cx cy]
    a = cx[0] * cx[0] + cx[1] * cx[1];
    b = cx[0] * cy[0] + cx[1] * cy[1];
    c = cy[0] * cy[0] + cy[1] * cy[1];
    tr = a + c;
    det = a * c - b * b;
    disc = tr * tr * 0.25f - det;
    disc = sqrt(MAX(disc, 0.0f));
    *smax = sqrt(MAX(tr * 0.5f + disc, 0.0f));
    *smin = sqrt(MAX(tr * 0.5f - disc, 0.0f));
    if (ext) {
        for (k = 0; k < 2; k++) {
            // eigenvector of [a b; b c] for the eigenvalue l, in the plane's (u, v)
            float l = tr * 0.5f + (k ? -disc : disc), dx, dy, len, w1, w2;
            if (fabs(b) > 1e-12f) {
                dx = b;
                dy = l - a;
            } else if ((a >= c) == !k) {
                dx = 1.0f;
                dy = 0.0f;
            } else {
                dx = 0.0f;
                dy = 1.0f;
            }
            len = sqrt(dx * dx + dy * dy);
            dx /= len;
            dy /= len;
            // the corners at (0, 0), (x1, 0), (x2, y2)
            w1 = x1 * dx;
            w2 = x2 * dx + y2 * dy;
            ext[k] = MAX(0.0f, MAX(w1, w2)) - MIN(0.0f, MIN(w1, w2));
        }
    }
    return qtrue;
}

static void EC_Audit(void) {
    int bad[3][EC_AUDIT_KINDS], printed[3] = {0, 0, 0}, checked = 0, s, kind, i, k;
    const char* const what[3] = {"uv", "outside", "unhidden"};

    if (!ec_hullOk) {
        ri.Printf(PRINT_WARNING, "edgechip audit: skipped (out of memory)\n");
        return;
    }
    if (!ecb.stamp) {
        ri.Printf(PRINT_WARNING, "edgechip audit: skipped (no brush grid)\n");
        return;
    }
    Com_Memset(bad, 0, sizeof(bad));
    for (s = 0; s < ec.w->numsurfaces; s++) {
        const ecBuild_t* b = &ec.builds[s];
        const srfBspSurface_t* cv = (const srfBspSurface_t*)ec.w->surfaces[s].data;
        float srcMax = 0.0f, srcMin = 0.0f, bestArea = -1.0f;

        if (!b->numIndexes)
            continue;
        // the surface's own mapping, from its biggest triangle
        for (i = 0; i + 2 < cv->numIndexes; i += 3) {
            const srfVert_t* v0 = &cv->verts[cv->indexes[i]];
            const srfVert_t* v1 = &cv->verts[cv->indexes[i + 1]];
            const srfVert_t* v2 = &cv->verts[cv->indexes[i + 2]];
            float area = EC_TriArea2(v0->xyz, v1->xyz, v2->xyz), smax, smin;
            if (area > bestArea && EC_StScale(v0->xyz, v1->xyz, v2->xyz, v0->st, v1->st, v2->st, &smax, &smin, NULL)) {
                bestArea = area;
                srcMax = smax;
                srcMin = smin;
            }
        }
        for (kind = 0; kind < EC_AUDIT_KINDS; kind++) {
            const int* idx;
            int from, to;

            switch (kind) {
            case 0: idx = b->indexes; from = 0; to = b->numFaceIndexes; break;
            case 1: idx = b->indexes; from = b->numFaceIndexes; to = b->numIndexes; break;
            case 2: idx = b->safe[0]; from = 0; to = b->numSafe[0]; break;
            case 3: idx = b->safe[1]; from = 0; to = b->hullFrom; break;
            default: idx = b->safe[1]; from = b->hullFrom; to = b->numSafe[1]; break;
            }
            for (i = from; i + 2 < to; i += 3) {
                const srfVert_t* v[3] = {&b->verts[idx[i]], &b->verts[idx[i + 1]], &b->verts[idx[i + 2]]};
                vec3_t c;
                float smax, smin, ext[2];
                int flags = 0;
                qboolean hides;

                checked++;
                VectorClear(c);
                for (k = 0; k < 3; k++)
                    VectorMA(c, 1.0f / 3.0f, v[k]->xyz, c);
                // a smear (or squeeze) shows when it runs farther than EC_AUDIT_RUN: a chamfer's few units of
                // projected face texture do not
                if (kind != 0 && kind != 2 && srcMax > 0.0f && EC_StScale(v[0]->xyz, v[1]->xyz, v[2]->xyz, v[0]->st, v[1]->st, v[2]->st, &smax, &smin, ext)) {
                    if ((smax > srcMax * EC_AUDIT_STRETCH && ext[0] > EC_AUDIT_RUN) || (smin * EC_AUDIT_STRETCH < srcMin && ext[1] > EC_AUDIT_RUN))
                        flags |= 1;
                }
                if (kind && !EC_InBrushes(c, 0.1f, qtrue, &hides))
                    flags |= 2;
                else if (kind && !hides)
                    flags |= 4;
                for (k = 0; k < 3; k++) {
                    if (!(flags & (1 << k)))
                        continue;
                    bad[k][kind]++;
                    if (printed[k] < 8) {
                        printed[k]++;
                        ri.Printf(PRINT_ALL, "edgechip audit: %s %s triangle of surface %d (%s) at %.1f %.1f %.1f\n", what[k], ec_auditKind[kind], s,
                                  ec.w->surfaces[s].shader->name, c[0], c[1], c[2]);
                    }
                }
            }
        }
    }
    ri.Printf(PRINT_ALL, "edgechip audit: %s: %d triangles checked; uv %d, outside %d, unhidden %d", ec.w->baseName, checked,
              bad[0][0] + bad[0][1] + bad[0][2] + bad[0][3] + bad[0][4], bad[1][0] + bad[1][1] + bad[1][2] + bad[1][3] + bad[1][4],
              bad[2][0] + bad[2][1] + bad[2][2] + bad[2][3] + bad[2][4]);
    for (k = 0; k < 3; k++) {
        ri.Printf(PRINT_ALL, " | %s", what[k]);
        for (kind = 0; kind < EC_AUDIT_KINDS; kind++)
            ri.Printf(PRINT_ALL, " %s %d", ec_auditKind[kind], bad[k][kind]);
    }
    ri.Printf(PRINT_ALL, "\n");
}

/* r_effectsStatus: surfaces of the loaded map that got chipped edges */
int R_EdgeChipSurfaces(void) {
    return ec_surfacesChipped;
}

void R_EdgeChipWorld(world_t* w, const byte* fileBase, int fileLen, const dheader_t* header) {
    const dmodel_t* model;
    int startTime, i, b, e, s, numChipped = 0, addedTris = 0, origTris = 0;
    int tEdges, tCut, tStrips, tSafety, tFinish;
    long long numSides = 0;
    int numModels;

    ec_vao = NULL;
    ecv_drawn = NULL;
    ecv_numDrawn = ecv_maxDrawn = 0;
    ECK_Free();
    ec_surfacesChipped = 0;
    if (!r_edgeChip->integer)
        return;

    startTime = ri.Milliseconds();

    Com_Memset(&ec, 0, sizeof(ec));
    ec_coveredSide = NULL;
    ec_stripsBuilt = ec_stripsSkipped = ec_stripsPatched = ec_stripTris = ec_stripsNoBackstop = 0;
    ec.w = w;
    ec.level = r_edgeChip->integer;
    ec.depthScale = Com_Clamp(0.25f, 3.0f, r_edgeChipDepth->value);

    if (!EC_Lump(header, fileLen, LUMP_MODELS, sizeof(dmodel_t), &numModels) || numModels < 1 ||
        !EC_Lump(header, fileLen, LUMP_BRUSHES, sizeof(dbrush_t), &ec.numBrushes) ||
        !EC_Lump(header, fileLen, LUMP_BRUSHSIDES, sizeof(dbrushside_t), &ec.numBrushSides) ||
        !EC_Lump(header, fileLen, LUMP_NODES, sizeof(dnode_t), &ec.numNodes) ||
        !EC_Lump(header, fileLen, LUMP_LEAFS, sizeof(dleaf_t), &ec.numLeafs) ||
        !EC_Lump(header, fileLen, LUMP_LEAFBRUSHES, sizeof(int), &ec.numLeafBrushes)) {
        ri.Printf(PRINT_WARNING, "edge chips: bad map lumps, skipped\n");
        return;
    }
    model = (const dmodel_t*)(fileBase + header->lumps[LUMP_MODELS].fileofs);
    ec.brushes = (const dbrush_t*)(fileBase + header->lumps[LUMP_BRUSHES].fileofs);
    ec.sides = (const dbrushside_t*)(fileBase + header->lumps[LUMP_BRUSHSIDES].fileofs);
    ec.nodes = (const dnode_t*)(fileBase + header->lumps[LUMP_NODES].fileofs);
    ec.leafs = (const dleaf_t*)(fileBase + header->lumps[LUMP_LEAFS].fileofs);
    ec.leafBrushes = (const int*)(fileBase + header->lumps[LUMP_LEAFBRUSHES].fileofs);
    if (!EC_ValidNodes()) {
        ri.Printf(PRINT_WARNING, "edge chips: bad map nodes, no solid tests\n");
        ec.numNodes = 0;
    }

    // solid brushes of the world model
    ec.brushSolid = calloc(ec.numBrushes + 1, 1);
    ec.brushFirstSide = malloc(sizeof(int) * (ec.numBrushes + 1));
    if (!ec.brushSolid || !ec.brushFirstSide) {
        EC_FREE(ec.brushSolid);
        EC_FREE(ec.brushFirstSide);
        return;
    }
    for (b = 0; b < ec.numBrushes; b++) {
        const dbrush_t* brush = &ec.brushes[b];
        ec.brushFirstSide[b] = -1;
        if (b < model->firstBrush || b >= model->firstBrush + model->numBrushes)
            continue;
        if (brush->shaderNum < 0 || brush->shaderNum >= w->numShaders)
            continue;
        if (!(w->shaders[brush->shaderNum].contentFlags & CONTENTS_SOLID))
            continue;
        if (!EC_ValidBrush(brush))
            continue;
        if (numSides + brush->numSides > EC_MAX_TOTAL_SIDES) {
            ri.Printf(PRINT_WARNING, "edge chips: too many brush sides, skipped\n");
            EC_FREE(ec.brushSolid);
            EC_FREE(ec.brushFirstSide);
            return;
        }
        ec.brushSolid[b] = 1;
        ec.brushFirstSide[b] = numSides;
        numSides += brush->numSides;
    }
    ec.numBSides = (int)numSides;

    EC_BuildSides();
    EC_BuildBrushGrid();
    tEdges = ri.Milliseconds();
    EC_FindCandidates();
    EC_BuildTouchGrid();
    EC_FindRims();
    EC_FindEdges();
    EC_FreeTouchGrid();
    if (r_edgeChipDebug->integer & 2) {
        EC_WriteCams();
        EC_KeepForSweep();
    }

    tCut = ri.Milliseconds();
    for (e = 0; e < ec.numEdges; e++) {
        ec.edges[e].dropped = 0;
        ec.edges[e].stripSurf = -1;
    }
    if ((r_edgeChipDebug->integer & 8) && r_edgeChipDebugPoint->string[0]) {
        vec3_t c, sa, sb;
        float r;
        // checking aid: the stretches near the point left plain
        if (sscanf(r_edgeChipDebugPoint->string, "%f %f %f %f", &c[0], &c[1], &c[2], &r) == 4) {
            for (e = 0; e < ec.numEdges; e++) {
                VectorMA(ec.edges[e].org, ec.edges[e].ua, ec.edges[e].dir, sa);
                VectorMA(ec.edges[e].org, ec.edges[e].ub, ec.edges[e].dir, sb);
                if (EC_SegSegDist2(c, c, sa, sb) <= r * r)
                    ec.edges[e].dropped = 1;
            }
        }
    }
    EC_MarkHulls();  // the brush grid stays for the safety nets (EC_NetTriHidden) and the audit
    EC_CloseJoints();
    // which bands touch which surface
    ec.surfFirstBand = malloc(sizeof(int) * (w->numsurfaces + 1));
    ec.surfNumBands = malloc(sizeof(int) * (w->numsurfaces + 1));
    Com_Memset(ec.surfNumBands, 0, sizeof(int) * (w->numsurfaces + 1));
    for (i = 0; i < 2; i++) {
        int total = 0;

        for (e = 0; e < ec.numEdges; e++) {
            for (s = 0; s < 2; s++) {
                const ecSide_t* side = &ec.bsides[ec.edges[e].side[s]];
                vec3_t mins, maxs;
                int c;

                EC_BandBounds(&ec.edges[e], s, mins, maxs);
                for (c = 0; c < side->numCand; c++) {
                    int sn = ec.cands[side->firstCand + c];
                    msurface_t* surf = &w->surfaces[sn];

                    if (!EC_BoundsTouch(mins, maxs, surf->cullinfo.bounds[0], surf->cullinfo.bounds[1]))
                        continue;
                    if (i == 0)
                        ec.surfNumBands[sn]++;
                    else
                        ec.bandEdge[ec.surfFirstBand[sn] + ec.surfNumBands[sn]++] = e * 2 + s;
                }
            }
        }

        if (i == 0) {
            for (s = 0; s < w->numsurfaces; s++) {
                ec.surfFirstBand[s] = total;
                total += ec.surfNumBands[s];
                ec.surfNumBands[s] = 0;
            }
            ec.numBands = total;
            ec.bandEdge = malloc(sizeof(int) * (total + 1));
        }
    }

    // cut the faces and close the gaps; again without the stretches that do not prove sealed
    ec.builds = malloc(sizeof(*ec.builds) * (w->numsurfaces + 1));
    Com_Memset(ec.builds, 0, sizeof(*ec.builds) * (w->numsurfaces + 1));
    ec_redoSurf = malloc(w->numsurfaces + 1);
    ec_redoEdge = malloc(ec.numEdges + 1);
    ec_surfStats = calloc(2 * (w->numsurfaces + 1), sizeof(int));
    Com_Memset(ec_redoSurf, 1, w->numsurfaces + 1);
    Com_Memset(ec_redoEdge, 1, ec.numEdges + 1);
    for (i = 0;; i++) {
        int dropped;

        if (i > 0) {
            int n;
            if (!ec_redoCells)
                ec_redoCells = malloc(EC_SEAL_HASH);
            n = EC_RedoClosure();
            if (r_edgeChipDebug->integer & 1)
                ri.Printf(PRINT_ALL, "edgechip: pass %d builds %d surfaces again\n", i + 1, n);
        }
        EC_BuildChips();
        if (i == 0)
            tStrips = ri.Milliseconds();
        if (!r_edgeChipVerify->integer && !(r_edgeChipDebug->integer & 4))
            break;  // the hulls and the nets stand behind every chip; the proof is a checking aid
        if (r_edgeChipDebug->integer & 4) {
            ec.numLeaksLeft = EC_Seal(qfalse);  // check only: keep every stretch, to look at the leaks
            ec.numPasses = 1;
            break;
        }
        dropped = EC_Seal(qtrue);
        ec.numPasses = i + 1;
        if (!dropped)
            break;
        ec.numDropped += dropped;
        if (i == EC_SEAL_PASSES - 1) {
            // (never seen) still leaking: build without them all, and count what is left
            EC_RedoClosure();
            EC_BuildChips();
            ec.numLeaksLeft = EC_Seal(qfalse);
            break;
        }
    }
    if (EC_CountChipped())
        EC_Conform();
    EC_SealFree();
    for (e = 0; e < ec.numEdges; e++) {
        int k = ec.edges[e].stripKind;
        ec_stripsBuilt += (k & EC_STRIP_BUILT) != 0;
        ec_stripsPatched += (k & EC_STRIP_PATCHED) != 0;
        ec_stripsSkipped += (k & EC_STRIP_SKIPPED) != 0;
    }
    ec.numCutFailed = ec.numTJunctionPolys = 0;
    for (s = 0; s < w->numsurfaces; s++) {
        ec.numCutFailed += ec_surfStats[2 * s];
        ec.numTJunctionPolys += ec_surfStats[2 * s + 1];
        ec_stripTris += (ec.builds[s].numIndexes - ec.builds[s].numFaceIndexes) / 3;
    }
    EC_FREE(ec_redoSurf);
    EC_FREE(ec_redoEdge);
    EC_FREE(ec_redoCells);
    EC_FREE(ec_surfStats);
    tSafety = ri.Milliseconds();
    ec_netTrisCut = 0;
    ec_bigTriSurf = -1;
    EC_SafetyNets();
    EC_BuildRims();
    if (r_edgeChipDebug->integer & 16)
        EC_Audit();
    EC_FreeBrushGrid();

    EC_FREE(ec_hullInset);
    EC_FREE(ec_hullSurf);
    EC_FREE(ec_hullPartner);
    EC_FREE(ec_hullOk);

    tFinish = ri.Milliseconds();
    ecv_numVerts = ecv_numIndexes = 0;
    for (s = 0; s < w->numsurfaces; s++) {
        if (!ec.builds[s].numIndexes)
            continue;
        origTris += ((srfBspSurface_t*)w->surfaces[s].data)->numIndexes / 3;
        EC_FinishSurface(s, &addedTris);
        if (w->surfaces[s].chipData)
            numChipped++;
    }
    EC_LinkPartners();
    EC_CreateVao();
    ec_surfacesChipped = ec_vao ? numChipped : 0;
    if (r_edgeChipDebugPoint->string[0])
        EC_DumpNear();
    if (r_edgeChipDebugPoint->string[0]) {
        vec3_t c, sa, sb;
        float r;
        // the stretches near the point
        if (sscanf(r_edgeChipDebugPoint->string, "%f %f %f %f", &c[0], &c[1], &c[2], &r) == 4) {
            for (e = 0; e < ec.numEdges; e++) {
                const ecEdge_t* E = &ec.edges[e];
                VectorMA(E->org, E->ua, E->dir, sa);
                VectorMA(E->org, E->ub, E->dir, sb);
                if (EC_SegSegDist2(c, c, sa, sb) > r * r)
                    continue;
                ri.Printf(PRINT_ALL, "edgechip: near stretch %d (%.2f %.2f %.2f)-(%.2f %.2f %.2f) n0 (%.2f %.2f %.2f) n1 (%.2f %.2f %.2f) brush %d vmax %.2f %.2f dropped %d strip %d\n", e,
                          sa[0], sa[1], sa[2], sb[0], sb[1], sb[2], E->n[0][0], E->n[0][1], E->n[0][2], E->n[1][0], E->n[1][1], E->n[1][2],
                          ec.bsides[E->side[0]].brush, E->vmax[0], E->vmax[1], E->dropped, E->stripSurf);
            }

            // the brushes around the point (any contents)
            {
                int bb;
                for (bb = 0; bb < ec.numBrushes; bb++) {
                    const dbrush_t* br = &ec.brushes[bb];
                    int k2, inside = 1;
                    for (k2 = 0; k2 < br->numSides && inside; k2++) {
                        const cplane_t* pl = &ec.w->planes[ec.sides[br->firstSide + k2].planeNum];
                        if (DotProduct(c, pl->normal) - pl->dist > r)
                            inside = 0;
                    }
                    if (inside && br->shaderNum >= 0 && br->shaderNum < ec.w->numShaders)
                        ri.Printf(PRINT_ALL, "edgechip: near brush %d contents %x shader %s solid %d\n", bb, ec.w->shaders[br->shaderNum].contentFlags,
                                  ec.w->shaders[br->shaderNum].shader, ec.brushSolid[bb]);
                }
                ri.Printf(PRINT_ALL, "edgechip: point in solid %d\n", EC_PointInSolid(c));
            }
        }
    }

    ri.Printf(PRINT_ALL, "r_edgeChip %d: %d convex edges, %d open stretches (%d closed, %d against a plain face, %d not cut), %d depth samples held back, %d cuts left whole, %d polygons rejoined, %d stretches left plain unsealed (%d passes), %d surfaces chipped, %d -> %d triangles (+%d, chamfers %d), static buffer %.1f MB, %d ms\n",
              ec.level, ec.numEdgesFound, ec.numEdgesExposed, ec_stripsBuilt, ec_stripsPatched, ec_stripsSkipped, ec.numSamplesClamped, ec.numCutFailed, ec.numTJunctionPolys, ec.numDropped, ec.numPasses, numChipped, origTris, origTris + addedTris, addedTris, ec_stripTris,
              (ecv_numVerts * sizeof(srfVert_t) + ecv_numIndexes * sizeof(unsigned)) / (1024.0f * 1024.0f), ri.Milliseconds() - startTime);

    if (ect.numHeld)
        ri.Printf(PRINT_ALL, "r_edgeChip: %d edge samples left plain where a curve or a model touches the edge\n", ect.numHeld);
    if (ecr.numRims)
        ri.Printf(PRINT_ALL, "r_edgeChip: %d curved rims chipped (%.0f units, %d chamfer triangles, %d samples left plain where something touches the rim)\n", ecr.numRims, ecr.length,
                  ecr.numTris, ecr.numHeld);
    if (ecr.numRims && (r_edgeChipDebug->integer & 1))
        ri.Printf(PRINT_ALL, "edgechip: curved rims going on into the next curve: %d vertexes slid along the border, %d left in place\n", ecr.numSlid, ecr.numPinned);
    if (ec_numJoined)
        ri.Printf(PRINT_ALL, "r_edgeChip: %d joints where a stretch goes on in the next brush\n", ec_numJoined);
    if (ec_numRimJoined)
        ri.Printf(PRINT_ALL, "r_edgeChip: %d joints where a stretch goes on in a curved rim (%d still open after the cut, %d end faces cut back)\n", ec_numRimJoined, ecr.numJoined, ecr.numLidFaces);

    if (r_edgeChipDebug->integer & 1)
        ri.Printf(PRINT_ALL, "edgechip: load times: sides %d ms, edges %d ms, chips %d ms, sealing %d ms, safety %d ms, buffer %d ms%s\n", tEdges - startTime,
                  tCut - tEdges, tStrips - tCut, tSafety - tStrips, tFinish - tSafety, ri.Milliseconds() - tFinish,
                  ec.numLeaksLeft ? " (LEAKS LEFT)" : "");
    if (r_edgeChipDebug->integer & 1)
        ri.Printf(PRINT_ALL, "edgechip: %d stretches overlapped one along the same line\n", ec.numEdgesOverlap);
    ri.Printf(PRINT_ALL, "r_edgeChip: %d inner hulls (%d triangles), %d stretches left plain for a brush too thin for its hull, %d on a brush that cannot hide one (sky, see-through); %d safety net triangles left out where no brush hides them\n",
              ec.numHulls, ec.numHullTris, ec.numHullDropped, ec.numHullUnsafe, ec_netTrisCut);

    // free
    EC_FREE(ecv_verts);
    EC_FREE(ecv_indexes);
    ecv_maxVerts = ecv_maxIndexes = 0;
    for (s = 0; s < w->numsurfaces; s++)
        EC_BuildFree(&ec.builds[s]);
    EC_FREE(ec.builds);
    EC_FREE(ec.bandEdge);
    EC_FREE(ec.surfFirstBand);
    EC_FREE(ec.surfNumBands);
    EC_FREE(ec.segs);
    EC_FREE(ec.su);
    EC_FREE(ec.sd[0]);
    EC_FREE(ec.sd[1]);
    EC_FREE(ec.sr);
    EC_FREE(ec.sr2);
    EC_FREE(ec.edges);
    EC_FREE(ec.cands);
    EC_FREE(ec.pairs);
    EC_FREE(ec.faces);
    EC_FREE(ec.surfOk);
    EC_FREE(ec.pts);
    EC_FREE(ec.bsides);
    EC_FREE(ec.brushFirstSide);
    EC_FREE(ec.brushSolid);
    EC_FREE(ec_free[0]);
    EC_FREE(ec_free[1]);
    ec_maxFree = 0;
    EC_FREE(ec_tjNext);
    EC_FREE(ec_tjCell[0]);
    EC_FREE(ec_tjCell[1]);
    ec_tjMax = 0;
}

/*
=============================================================================
edgechip_sweep <cams file> [tag] [threshold] [natural]: a see-through check.  Every
camera of the file is rendered three times (plain edges, chipped, plain
again) with only the world in view, and the depth buffers are read back: a
pixel where the chipped world is farther than the plain one by more than the
threshold (default 16 units) while both plain renders agree shows something
the plain wall hides.  With "natural" the chipped render chips only what
r_edgeChipDistance asks for (neighbours drawn plain).  The counts go to
edgechip/<map>_sweep_<tag>.txt.

edgechip_view <x y z pitch yaw [fov]> | off: holds the view there (world only
is not forced), for screenshots of what the sweep found.
=============================================================================
*/

typedef struct {
    vec3_t org;
    vec3_t angles;
    float fov;
} ecCam_t;

static struct {
    ecCam_t* cams;
    int numCams, cur, phase;
    qboolean active;
    float threshold;
    char tag[64];
    float* lin[3];
    byte* mask;
    int w, h, maxPixels, numMasks;
    int camsSeeThrough, camsFarther, camsDone, camsSkipped;
    long long pixels, holePixels;
    char* report;
    int reportLen, reportMax;
    qboolean hold;
    ecCam_t holdCam;
} ecs;

static void ECS_Report(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void ECS_Report(const char* fmt, ...) {
    va_list ap;
    int n;

    if (ecs.reportLen + 512 > ecs.reportMax) {
        int newMax = ecs.reportMax ? ecs.reportMax * 2 : 65536;
        char* nr = malloc(newMax);
        if (!nr)
            return;
        if (ecs.report) {
            Com_Memcpy(nr, ecs.report, ecs.reportLen);
            free(ecs.report);
        }
        ecs.report = nr;
        ecs.reportMax = newMax;
    }
    va_start(ap, fmt);
    n = Q_vsnprintf(ecs.report + ecs.reportLen, 511, fmt, ap);
    va_end(ap);
    if (n > 0)
        ecs.reportLen += MIN(n, 510);
}

static void ECS_Stop(void) {
    int i;

    for (i = 0; i < 3; i++)
        EC_FREE(ecs.lin[i]);
    EC_FREE(ecs.mask);
    EC_FREE(ecs.cams);
    EC_FREE(ecs.report);
    ecs.reportLen = ecs.reportMax = 0;
    ecs.maxPixels = 0;
    ecs.active = qfalse;
}

static void ECS_Finish(void) {
    char name[MAX_QPATH];
    const char* map = tr.world ? tr.world->baseName : "none";

    ECS_Report("summary: %d cameras, %d skipped, %d with farther pixels (%lld), %d with holes through solid (%lld pixels), threshold %.1f%s\n",
               ecs.camsDone, ecs.camsSkipped, ecs.camsFarther, ecs.pixels, ecs.camsSeeThrough, ecs.holePixels, ecs.threshold,
               eck.valid ? "" : ", no solid data (r_edgeChipDebug 2 at load)");
    ri.Printf(PRINT_ALL, "edgechip_sweep %s %s: %d cameras, %d skipped, %d with farther pixels (%lld), %d with holes through solid (%lld pixels)\n", map,
              ecs.tag, ecs.camsDone, ecs.camsSkipped, ecs.camsFarther, ecs.pixels, ecs.camsSeeThrough, ecs.holePixels);
    Com_sprintf(name, sizeof(name), "edgechip/%s_sweep_%s.txt", map, ecs.tag);
    if (ecs.report)
        ri.FS_WriteFile(name, ecs.report, ecs.reportLen);
    ECS_Stop();
}

static void R_EdgeChipSweep_f(void) {
    char* text = NULL;
    const char* p;
    int len, maxCams;

    if (ri.Cmd_Argc() < 2) {
        ri.Printf(PRINT_ALL, "usage: edgechip_sweep <cams file | stop> [tag] [threshold] [natural]\n");
        return;
    }
    if (!Q_stricmp(ri.Cmd_Argv(1), "stop")) {
        if (ecs.active)
            ECS_Finish();
        return;
    }
    if (!tr.world || !r_edgeChip->integer) {
        ri.Printf(PRINT_ALL, "edgechip_sweep: needs a map and r_edgeChip\n");
        return;
    }

    ECS_Stop();
    len = ri.FS_ReadFile(ri.Cmd_Argv(1), (void**)&text);
    if (len <= 0 || !text) {
        ri.Printf(PRINT_ALL, "edgechip_sweep: can't read %s\n", ri.Cmd_Argv(1));
        return;
    }

    maxCams = len / 12 + 1;
    ecs.cams = malloc(sizeof(*ecs.cams) * maxCams);
    ecs.numCams = 0;
    p = text;
    while (ecs.cams && *p && ecs.numCams < maxCams) {
        ecCam_t* c = &ecs.cams[ecs.numCams];
        char line[256];
        int n = 0;

        // one line at a time: no number is read across a line end
        while (p[n] && p[n] != '\n' && n < (int)sizeof(line) - 1) {
            line[n] = p[n];
            n++;
        }
        line[n] = 0;
        if (sscanf(line, "%f %f %f %f %f %f", &c->org[0], &c->org[1], &c->org[2], &c->angles[PITCH], &c->angles[YAW], &c->fov) == 6) {
            c->angles[ROLL] = 0.0f;
            ecs.numCams++;
        }
        while (*p && *p != '\n')
            p++;
        if (*p)
            p++;
    }
    ri.FS_FreeFile(text);

    if (!ecs.numCams) {
        ECS_Stop();
        ri.Printf(PRINT_ALL, "edgechip_sweep: no cameras in %s\n", ri.Cmd_Argv(1));
        return;
    }

    Q_strncpyz(ecs.tag, ri.Cmd_Argc() > 2 ? ri.Cmd_Argv(2) : "run", sizeof(ecs.tag));
    // the tag goes into a file name: letters, digits, '-' and '_' only
    for (p = ecs.tag; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_')
            ecs.tag[p - ecs.tag] = '_';
    }
    ecs.threshold = ri.Cmd_Argc() > 3 ? atof(ri.Cmd_Argv(3)) : 16.0f;
    // natural: the chipped render chips what r_edgeChipDistance says (the plain one stays plain)
    ecs_natural = ri.Cmd_Argc() > 4 && !Q_stricmp(ri.Cmd_Argv(4), "natural");
    ecs.cur = ecs.phase = 0;
    ecs.numMasks = 0;
    ecs.camsSeeThrough = ecs.camsFarther = ecs.camsDone = ecs.camsSkipped = 0;
    ecs.pixels = ecs.holePixels = 0;
    ecs.active = qtrue;
    ECS_Report("# edgechip_sweep %s, %d cameras, threshold %.1f\n# cam x y z pitch yaw fov fartherPixels maxExcess px py plainHit(x y z) chippedHit(x y z) holes holePixels hx hy holeSolidPoint(x y z)\n",
               ri.Cmd_Argv(1), ecs.numCams, ecs.threshold);
    ri.Printf(PRINT_ALL, "edgechip_sweep: %d cameras\n", ecs.numCams);
}

static void R_EdgeChipView_f(void) {
    ecCam_t* c = &ecs.holdCam;

    if (ri.Cmd_Argc() < 6) {
        ecs.hold = qfalse;
        return;
    }
    VectorSet(c->org, atof(ri.Cmd_Argv(1)), atof(ri.Cmd_Argv(2)), atof(ri.Cmd_Argv(3)));
    VectorSet(c->angles, atof(ri.Cmd_Argv(4)), atof(ri.Cmd_Argv(5)), 0.0f);
    c->fov = ri.Cmd_Argc() > 6 ? atof(ri.Cmd_Argv(6)) : 90.0f;
    ecs.hold = qtrue;
}

static void ECS_SetView(refdef_t* fd, const ecCam_t* c) {
    float fovX = Com_Clamp(10.0f, 150.0f, c->fov);
    float x = fd->width / tan(fovX / 360.0f * M_PI);

    VectorCopy(c->org, fd->vieworg);
    AnglesToAxis(c->angles, fd->viewaxis);
    fd->fov_x = fovX;
    fd->fov_y = atan2(fd->height, x) * 360.0f / M_PI;
    // the extra block (sun) sits after the caller's refdef: not in this copy
    fd->rdflags &= ~(RDF_EXTRA | RDF_SUNLIGHT);
}

/*
Front end, for each scene: the sweep's (or the held) view in a copy of the
refdef.  Returns qtrue when the copy is to be used; *worldOnly then asks for
the scene's entities, lights and polygons to be dropped.
*/
qboolean R_EdgeChipSweepView(const refdef_t* fd, refdef_t* out, qboolean* worldOnly) {
    ecs_framePhase = -1;
    *worldOnly = qfalse;
    if (fd->rdflags & RDF_NOWORLDMODEL)
        return qfalse;

    if (ecs.active) {
        if (!tr.world || ecs.cur >= ecs.numCams) {
            ECS_Finish();
            return qfalse;
        }
        *out = *fd;
        ECS_SetView(out, &ecs.cams[ecs.cur]);
        ecs_framePhase = ecs.phase;
        *worldOnly = qtrue;
        return qtrue;
    }
    if (ecs.hold) {
        *out = *fd;
        ECS_SetView(out, &ecs.holdCam);
        return qtrue;
    }
    return qfalse;
}

/*
A pixel where the chipped world is seen farther away is a hole when its ray,
from the plain hit on, runs through solid that no chipped edge reaches: the
chips' own notches (and the bit more they show around a corner) are not.
*/
static qboolean ECS_Hole(const vec3_t org, const vec3_t ray, float ta, float tc, vec3_t where) {
    float t, end = MIN(tc, ta + 512.0f);
    int open = 0;
    qboolean wasSolid = qfalse, deep = qfalse;
    vec3_t p;

    for (t = MAX(ta - 1.0f, 0.0f); t < end; t += 0.5f) {
        VectorMA(org, t, ray, p);
        if (!ECK_PointInSolid(p)) {
            if (wasSolid && ++open > 4)
                return qfalse;  // out of the first solid run: the rest is open in both worlds
            if (!wasSolid && t > ta + 2.0f)
                return qfalse;  // the plain hit is not a brush face (sky, models): no chip there
            continue;
        }
        wasSolid = qtrue;
        open = 0;
        if (!deep && !ECK_NearChip(p)) {
            VectorCopy(p, where);
            deep = qtrue;
        }
    }
    if (!deep)
        return qfalse;
    // what the chipped world shows is still inside the solid (an inner hull): wall, not what is behind it
    VectorMA(org, tc - 0.1f, ray, p);
    return !ECK_PointInSolid(p);
}

static void ECS_Compare(void) {
    const ecCam_t* c = &ecs.cams[ecs.cur];
    int x, y, count = 0, valid = 0, bx = 0, by = 0, holes = 0, stride, hx = -1, hy = -1;
    float best = 0.0f;
    float tx = tan(c->fov / 360.0f * M_PI);
    float ty = tx * ecs.h / (float)ecs.w;
    vec3_t axis[3], holeAt = {0, 0, 0};

    AnglesToAxis(c->angles, axis);
    Com_Memset(ecs.mask, 0, ecs.w * ecs.h);

    for (y = 0; y < ecs.h; y++) {
        for (x = 0; x < ecs.w; x++) {
            int i = y * ecs.w + x;
            float a = ecs.lin[0][i], b = ecs.lin[2][i], ch = ecs.lin[1][i];

            if (fabs(a - b) > 0.25f + 0.002f * a)
                continue;
            valid++;
            if (ch - a > ecs.threshold) {
                ecs.mask[i] = 100;
                count++;
                if (ch - a > best) {
                    best = ch - a;
                    bx = x;
                    by = y;
                }
            }
        }
    }

    // the farther pixels, through solid or not (every pixel, or every other one when there are many)
    stride = (count > 40000) ? 2 : 1;
    if (count && eck.valid) {
        for (y = 0; y < ecs.h; y += stride) {
            for (x = 0; x < ecs.w; x += stride) {
                int i = y * ecs.w + x;
                float a = ecs.lin[0][i], b = ecs.lin[2][i], ch = ecs.lin[1][i];
                vec3_t ray, where;
                float len;

                if (fabs(a - b) > 0.25f + 0.002f * a || ch - a <= ecs.threshold)
                    continue;
                VectorCopy(axis[0], ray);
                VectorMA(ray, -(2.0f * (x + 0.5f) / ecs.w - 1.0f) * tx, axis[1], ray);
                VectorMA(ray, (2.0f * (y + 0.5f) / ecs.h - 1.0f) * ty, axis[2], ray);
                len = VectorNormalize(ray);
                if (ECS_Hole(c->org, ray, a * len, ch * len, where)) {
                    ecs.mask[i] = 255;
                    holes += stride * stride;
                    if (hx < 0) {
                        hx = x;
                        hy = y;
                        VectorCopy(where, holeAt);
                    }
                    // the first hole pixels of the camera, one by one (a comment line: the cameras' lines stay as they were)
                    // "beside": how far the plain world is, one pixel away, from what this pixel shows chipped (a small
                    // number is an outline that moved by a pixel: what shows was in view next to it already)
                    if (holes <= 16 * stride * stride) {
                        float beside = 1e9f;
                        int dx, dy;

                        for (dy = -1; dy <= 1; dy++) {
                            for (dx = -1; dx <= 1; dx++) {
                                int nx = x + dx, ny = y + dy;
                                if ((dx || dy) && nx >= 0 && nx < ecs.w && ny >= 0 && ny < ecs.h)
                                    beside = MIN(beside, (float)fabs(ecs.lin[0][ny * ecs.w + nx] - ch));
                            }
                        }
                        ECS_Report("# hole %d %d %d plain %.2f (%.1f %.1f %.1f) chipped %.2f (%.1f %.1f %.1f) solid at (%.1f %.1f %.1f) beside %.2f\n", ecs.cur, x, y,
                                   a * len, c->org[0] + ray[0] * a * len, c->org[1] + ray[1] * a * len, c->org[2] + ray[2] * a * len, ch * len,
                                   c->org[0] + ray[0] * ch * len, c->org[1] + ray[1] * ch * len, c->org[2] + ray[2] * ch * len, where[0], where[1], where[2],
                                   beside * len);
                    }
                }
            }
        }
    }

    ecs.camsDone++;
    if (valid < ecs.w * ecs.h / 2)
        ecs.camsSkipped++;
    if (count) {
        vec3_t ray, hitA, hitC;
        float sx = (2.0f * (bx + 0.5f) / ecs.w - 1.0f) * tx;
        float sy = (2.0f * (by + 0.5f) / ecs.h - 1.0f) * ty;

        VectorCopy(axis[0], ray);
        VectorMA(ray, -sx, axis[1], ray);
        VectorMA(ray, sy, axis[2], ray);
        VectorMA(c->org, ecs.lin[0][by * ecs.w + bx], ray, hitA);
        VectorMA(c->org, ecs.lin[1][by * ecs.w + bx], ray, hitC);

        ecs.camsFarther++;
        ecs.pixels += count;
        if (holes) {
            ecs.camsSeeThrough++;
            ecs.holePixels += holes;
            // the first cameras with holes: a mask (255 hole, 100 farther, 0 same), top row first
            if (ecs.numMasks < 60 && tr.world) {
                int hdr, row;
                char name[MAX_QPATH];
                byte* pgm = malloc(ecs.w * ecs.h + 64);

                if (pgm) {
                    hdr = Com_sprintf((char*)pgm, 64, "P5\n%d %d\n255\n", ecs.w, ecs.h);
                    for (row = 0; row < ecs.h; row++)
                        Com_Memcpy(pgm + hdr + row * ecs.w, ecs.mask + (ecs.h - 1 - row) * ecs.w, ecs.w);
                    Com_sprintf(name, sizeof(name), "edgechip/masks/%s_%s_%d.pgm", tr.world->baseName, ecs.tag, ecs.cur);
                    ri.FS_WriteFile(name, pgm, hdr + ecs.w * ecs.h);
                    free(pgm);
                    ecs.numMasks++;
                }
            }
        }
        ECS_Report("%d %.2f %.2f %.2f %.2f %.2f %.0f %d %.1f %d %d %.1f %.1f %.1f %.1f %.1f %.1f holes %d %d %d %.1f %.1f %.1f\n", ecs.cur, c->org[0],
                   c->org[1], c->org[2], c->angles[PITCH], c->angles[YAW], c->fov, count, best, bx, by, hitA[0], hitA[1], hitA[2], hitC[0], hitC[1],
                   hitC[2], holes, hx, hy, holeAt[0], holeAt[1], holeAt[2]);
    }
}

/*
Back end, after the opaque world of the main view: reads its depth, as
distances along the view axis.
*/
void RB_EdgeChipCapture(void) {
    const viewParms_t* vp = &backEnd.viewParms;
    FBO_t* fbo = glState.currentFBO;
    float* lin;
    int i, n, phase = ecs_framePhase;
    float p10, p14;

    if (phase < 0 || !ecs.active)
        return;
    if (vp->isPortal || (vp->flags & (VPF_SHADOWMAP | VPF_DEPTHSHADOW)) || (backEnd.refdef.rdflags & RDF_NOWORLDMODEL) || (vp->targetFbo && vp->targetFbo == tr.renderCubeFbo))
        return;
    ecs_framePhase = -1;

    n = vp->viewportWidth * vp->viewportHeight;
    if (n > ecs.maxPixels) {
        for (i = 0; i < 3; i++) {
            EC_FREE(ecs.lin[i]);
            ecs.lin[i] = malloc(n * sizeof(float));
        }
        EC_FREE(ecs.mask);
        ecs.mask = malloc(n + 32);
        ecs.maxPixels = n;
    }
    if (!ecs.lin[0] || !ecs.lin[1] || !ecs.lin[2] || !ecs.mask) {
        ECS_Stop();
        return;
    }
    ecs.w = vp->viewportWidth;
    ecs.h = vp->viewportHeight;
    lin = ecs.lin[phase];

    if (tr.msaaResolveFbo && fbo == tr.renderFbo) {
        FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        FBO_Bind(tr.msaaResolveFbo);
    }
    qglReadPixels(vp->viewportX, vp->viewportY, ecs.w, ecs.h, GL_DEPTH_COMPONENT, GL_FLOAT, lin);
    FBO_Bind(fbo);

    // window depth to the distance along the view axis
    p10 = vp->projectionMatrix[10];
    p14 = vp->projectionMatrix[14];
    for (i = 0; i < n; i++) {
        float zn = 2.0f * lin[i] - 1.0f;
        lin[i] = (fabs(zn + p10) > 1e-7f) ? p14 / (zn + p10) : vp->zFar;
        if (lin[i] < 0.0f || lin[i] > vp->zFar)
            lin[i] = vp->zFar;
    }

    if (phase < 2) {
        ecs.phase++;
        return;
    }
    ECS_Compare();
    ecs.phase = 0;
    ecs.cur++;
    if (ecs.cur % 200 == 0)
        ri.Printf(PRINT_ALL, "edgechip_sweep: %d / %d\n", ecs.cur, ecs.numCams);
}
