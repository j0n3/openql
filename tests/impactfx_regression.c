/* Impact effects regression (FX-70): the pure parts of the impact debris and
 * of the damage decals, without engine, renderer or map.
 *
 *  - the textured chip meshes (code/cgame/cg_impactmesh.h): closed, the
 *    triangles of each consistently wound, convex, none degenerate.
 *  - the damage decal bookkeeping (code/cgame/cg_damagedecal_logic.h): the
 *    fade (full, then down smoothly, gone at the end of the life), the pool
 *    (free slots first, then the oldest; a seek back frees), a long burst
 *    of marks through a small pool, the light direction tiles, the variant
 *    sets, the sizes and the atlas coordinates.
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
#include "../code/cgame/cg_damagedecal_logic.h"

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

static void TestFade(void) {
    const int life = 9000;
    float prev = 1.0f;
    int age;

    CHECK(DD_FadeAt(-1, life) == 0.0f, "before birth");
    CHECK(DD_FadeAt(0, life) == 1.0f, "at birth");
    CHECK(DD_FadeAt(life * 2 / 3 - 1, life) == 1.0f, "full for two thirds");
    CHECK(DD_FadeAt(life, life) == 0.0f, "gone at the end");
    CHECK(DD_FadeAt(life + 5000, life) == 0.0f, "gone after the end");
    CHECK(DD_FadeAt(100, 0) == 0.0f, "a free slot");
    for (age = 0; age <= life; age += 7) {
        float f = DD_FadeAt(age, life);

        CHECK(f >= 0.0f && f <= 1.0f, "fade %f out of range at %d", f, age);
        CHECK(f <= prev + 1e-6f, "fade rises at %d (%f after %f)", age, f, prev);
        // smooth: no step bigger than a frame's worth of a linear fade, times the curve's slope
        CHECK(prev - f < 0.0036f, "fade jumps at %d (%f after %f)", age, f, prev);
        prev = f;
    }
    CHECK(fabsf(DD_FadeAt(life - life / 6, life) - 0.5f) < 0.01f, "half way down the fade");
}

static void TestPool(void) {
    ddAge_t ages[DD_POOL_MIN];
    int i, slot;

    memset(ages, 0, sizeof(ages));
    CHECK(DD_PickSlot(ages, DD_POOL_MIN, 1000) == 0, "empty pool: the first slot");
    for (i = 0; i < DD_POOL_MIN; i++) {
        ages[i].born = 1000 + i * 10;
        ages[i].life = 5000;
    }
    slot = DD_PickSlot(ages, DD_POOL_MIN, 2000);
    CHECK(slot == 0, "full pool: the oldest (got %d)", slot);
    ages[0].born = 1500;
    slot = DD_PickSlot(ages, DD_POOL_MIN, 2000);
    CHECK(slot == 1, "full pool: the oldest after a refill (got %d)", slot);
    ages[7].life = 0;
    CHECK(DD_PickSlot(ages, DD_POOL_MIN, 2000) == 7, "a free slot before the oldest");
    ages[7].life = 5000;
    CHECK(DD_PickSlot(ages, DD_POOL_MIN, 1000 + 3 * 10 + 5000) == 1, "an expired slot is free");
    CHECK(DD_SlotFree(&ages[3], 900), "born after now (a seek back): free");
    CHECK(!DD_SlotFree(&ages[3], 1100), "alive");
}

/* A rocket spam: a mark every 30 ms for 9 s through a pool of 256 that lasts 9 s. */
static void TestPoolBurst(void) {
    static ddAge_t ages[256];
    const int pool = 256, life = 9000;
    int t, made = 0, evicted = 0, maxLive = 0, i;

    memset(ages, 0, sizeof(ages));
    for (t = 0; t < 9000; t += 30) {
        int s = DD_PickSlot(ages, pool, t), live = 0;

        if (!DD_SlotFree(&ages[s], t)) {
            evicted++;
        }
        ages[s].born = t;
        ages[s].life = life;
        made++;
        for (i = 0; i < pool; i++) {
            live += DD_FadeAt(t - ages[i].born, ages[i].life) > 0.0f;
        }
        maxLive = live > maxLive ? live : maxLive;
    }
    CHECK(made == 300, "made %d", made);
    CHECK(evicted == 300 - pool, "dropped %d for a full pool, expected %d", evicted, 300 - pool);
    CHECK(maxLive == pool, "at most the pool alive (%d)", maxLive);
    for (i = 0, t = 9000 + life; i < pool; i++) {
        CHECK(DD_FadeAt(t - ages[i].born, ages[i].life) == 0.0f, "slot %d still shows after its life", i);
        CHECK(DD_SlotFree(&ages[i], t), "slot %d not freed after its life", i);
    }
}

static void TestTables(void) {
    int m, h, k;
    float st[2];

    for (k = 0; k < 64; k++) {
        float a = k * 6.28318531f / 64.0f - 3.14159265f;
        int bin = DD_AzimuthBin(a), want = ((int)floorf(a / (6.28318531f / 8.0f) + 0.5f) % 8 + 8) % 8;

        CHECK(bin >= 0 && bin < DD_AZIMUTHS, "bin %d", bin);
        CHECK(bin == want, "angle %f: bin %d, want %d", a, bin, want);
    }
    CHECK(DD_AzimuthBin(0.0f) == 0 && DD_AzimuthBin(1.5707963f) == 2 && DD_AzimuthBin(-1.5707963f) == 6 &&
              DD_AzimuthBin(3.1415926f) == 4,
          "the four axes");
    for (m = -1; m <= DD_NUM_MATS; m++) {
        for (h = -1; h <= DD_NUM_HITS; h++) {
            for (k = 0; k <= 20; k++) {
                int v = DD_PickVariant(m, h, k / 20.0f * 0.9999f);

                CHECK(v >= 0 && v < DD_VARIANTS, "material %d, hit %d: variant %d", m, h, v);
            }
        }
    }
    for (m = 0; m < DD_NUM_MATS; m++) {
        for (h = 0; h < DD_NUM_HITS; h++) {
            CHECK(ddVariantSets[m][h][0] >= 0, "material %d, hit %d: no variant", m, h);
        }
        // every variant of an explosion's set is reachable
        for (k = 0; k < 4 && ddVariantSets[m][DD_HIT_EXPLOSIVE][k] >= 0; k++) {
            int seen = 0, j;

            for (j = 0; j < 100; j++) {
                seen |= DD_PickVariant(m, DD_HIT_EXPLOSIVE, j / 100.0f) == ddVariantSets[m][DD_HIT_EXPLOSIVE][k];
            }
            CHECK(seen, "material %d: variant %d never picked", m, ddVariantSets[m][DD_HIT_EXPLOSIVE][k]);
        }
    }
    CHECK(DD_Radius(DD_HIT_EXPLOSIVE, 0.0f) > 15.0f && DD_Radius(DD_HIT_EXPLOSIVE, 1.0f) < 40.0f, "explosion size");
    CHECK(DD_Radius(DD_HIT_BULLET, 1.0f) < 8.0f, "bullet size");
    for (m = 0; m < DD_VARIANTS; m++) {
        for (h = 0; h < DD_AZIMUTHS; h++) {
            DD_TileST(m, h, -0.5f, 1.5f, st);
            CHECK(st[0] >= m / 8.0f && st[0] <= (m + 1) / 8.0f && st[1] >= h / 8.0f && st[1] <= (h + 1) / 8.0f,
                  "tile %d,%d: %f %f outside", m, h, st[0], st[1]);
        }
    }
}

int main(void) {
    TestMeshes();
    TestFade();
    TestPool();
    TestPoolBurst();
    TestTables();
    printf("impactfx regression: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
