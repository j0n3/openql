/* Impact effects regression (FX-70): the pure parts of the impact debris and
 * of the damage decals, without engine, renderer or map.
 *
 *  - the textured chip meshes (code/cgame/cg_impactmesh.h): closed, the
 *    triangles of each consistently wound, convex, none degenerate.
 *
 * Build and run (macOS / Linux):
 *   cc -O1 -o impactfx-regression tests/impactfx_regression.c -lm && ./impactfx-regression
 * Windows, from a VS x64 developer shell:
 *   cl /nologo tests\impactfx_regression.c /Fe:impactfx-regression.exe && impactfx-regression.exe
 * Exit code 0 when everything passes.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../code/cgame/cg_impactmesh.h"

static int failures, checks;

#define CHECK(cond, ...)                         \
    do {                                         \
        checks++;                                \
        if (!(cond)) {                           \
            failures++;                          \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
        }                                        \
    } while (0)

static void Sub(const float* a, const float* b, float* o) {
    o[0] = a[0] - b[0];
    o[1] = a[1] - b[1];
    o[2] = a[2] - b[2];
}

static void Cross(const float* a, const float* b, float* o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static float Dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void TestMeshes(void) {
    int i, j, k;

    for (i = 0; i < DBR_NUM_MESHES; i++) {
        const dbrMesh_t* m = &dbrMeshes[i];
        int edgeCount[DBR_MESH_MAX_VERTS][DBR_MESH_MAX_VERTS];
        float c[3] = {0, 0, 0};
        int outward = 0, inward = 0;

        CHECK(m->numVerts >= 4 && m->numVerts <= DBR_MESH_MAX_VERTS, "%s: %d corners", m->name, m->numVerts);
        CHECK(m->numTris >= 4 && m->numTris <= DBR_MESH_MAX_TRIS, "%s: %d triangles", m->name, m->numTris);
        // a closed triangle mesh of genus 0: V - E + F = 2, E = 3F/2
        CHECK(m->numVerts - m->numTris * 3 / 2 + m->numTris == 2, "%s: Euler characteristic", m->name);
        memset(edgeCount, 0, sizeof(edgeCount));
        for (j = 0; j < m->numVerts; j++) {
            c[0] += m->v[j][0] / m->numVerts;
            c[1] += m->v[j][1] / m->numVerts;
            c[2] += m->v[j][2] / m->numVerts;
        }
        for (j = 0; j < m->numTris; j++) {
            const unsigned char* t = m->t[j];
            float e1[3], e2[3], n[3], mid[3], area;

            for (k = 0; k < 3; k++) {
                CHECK(t[k] < m->numVerts, "%s: triangle %d corner %d out of range", m->name, j, k);
                // directed edges: a consistently wound closed mesh has each once
                edgeCount[t[k]][t[(k + 1) % 3]]++;
            }
            Sub(m->v[t[1]], m->v[t[0]], e1);
            Sub(m->v[t[2]], m->v[t[0]], e2);
            Cross(e1, e2, n);
            area = 0.5f * sqrtf(Dot(n, n));
            CHECK(area > 0.005f, "%s: triangle %d degenerate (area %.4f)", m->name, j, area);
            for (k = 0; k < 3; k++) {
                mid[k] = (m->v[t[0]][k] + m->v[t[1]][k] + m->v[t[2]][k]) / 3.0f - c[k];
            }
            if (Dot(n, mid) > 0.0f) {
                outward++;
            } else {
                inward++;
            }
            // convex: every corner on the inner side of this face's plane
            for (k = 0; k < m->numVerts; k++) {
                float d[3], side;

                Sub(m->v[k], m->v[t[0]], d);
                side = Dot(d, n) / sqrtf(Dot(n, n));
                if (Dot(n, mid) < 0.0f) {
                    side = -side;
                }
                CHECK(side < 1e-3f, "%s: corner %d outside the plane of triangle %d (%.4f)", m->name, k, j, side);
            }
        }
        CHECK(outward == m->numTris || inward == m->numTris, "%s: mixed winding (%d out, %d in)", m->name, outward,
              inward);
        for (j = 0; j < m->numVerts; j++) {
            for (k = 0; k < m->numVerts; k++) {
                if (edgeCount[j][k] || edgeCount[k][j]) {
                    CHECK(edgeCount[j][k] == 1 && edgeCount[k][j] == 1, "%s: edge %d-%d used %d/%d times", m->name, j,
                          k, edgeCount[j][k], edgeCount[k][j]);
                }
            }
        }
    }
}

int main(void) {
    TestMeshes();
    printf("impactfx regression: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
