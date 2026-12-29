/*
 * R-05: players kicked with "Flooding the server".
 *
 * The game spawned a client twice in one server frame (heats going live, a
 * join during heats). The two teleport bit flips cancelled out and the spawn
 * count rose by 2, so the cgame's prediction swapped between the two
 * snapshots' counts every frame and each swap ran CG_Respawn (raceinit,
 * specresp) again. The server's flood score only counted commands in one
 * server frame, and at com_maxfps 1000 that was enough to drop the client.
 *
 * 1. CG_NewSpawnCount (code/cgame/cg_respawn.h): one CG_Respawn per spawn
 *    through that swap, and normal spawns, team changes (the count restarts)
 *    and map restarts as before.
 * 2. SV_FloodScore (code/server/sv_flood.h): the score decays continuously,
 *    a burst of sv_floodProtect commands still drops, a steady command a
 *    second never does, and two a second does in the end.
 */
#include <stdio.h>

#define ID_INLINE inline
#include "../code/cgame/cg_respawn.h"
#include "../code/server/sv_flood.h"

static int failures;

#define CHECK(cond, ...)                         \
    do {                                         \
        if (!(cond)) {                           \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
            failures++;                          \
        }                                        \
    } while (0)

/*
 * A model of the cgame's per frame prediction: the predicted count comes
 * from nextSnap unless this or the next frame teleports, and a respawn sets
 * thisFrameTeleport for the next frame. Returns how many CG_Respawn calls
 * `frames` frames between two snapshots make.
 */
static int RespawnsBetween(int snapCount, int nextCount, int nextTeleports, int frames, int *handled,
                           int *predicted) {
    int f, n = 0, thisFrameTeleport = 0;

    for (f = 0; f < frames; f++) {
        int count = (!nextTeleports && !thisFrameTeleport) ? nextCount : snapCount;

        thisFrameTeleport = 0;  // CG_CheckPredictionError clears it
        if (CG_NewSpawnCount(count, *predicted, handled, 1, snapCount, nextCount)) {
            n++;
            thisFrameTeleport = 1;  // CG_Respawn
        }
        *predicted = count;
    }
    return n;
}

/* The snapshot transition: the next snapshot becomes cg.snap. */
static int Transition(int newSnapCount, int *handled, int *predicted) {
    int n = CG_NewSpawnCount(newSnapCount, *predicted, handled, 0, newSnapCount, 0);

    *predicted = newSnapCount;
    return n;
}

static void TestRespawnGuard(void) {
    int handled, predicted, n;

    // the bug: a double spawn (count 5 -> 7, the teleport bit unchanged),
    // 25 frames at 1000 fps before the next snapshot
    handled = predicted = 5;
    n = RespawnsBetween(5, 7, 0, 25, &handled, &predicted);
    n += Transition(7, &handled, &predicted);
    n += RespawnsBetween(7, 7, 0, 25, &handled, &predicted);
    CHECK(n == 1, "double spawn: %d respawns, want 1", n);

    // without the guard (plain "count changed") the same frames respawn on
    // every other frame: the flood
    {
        int f, old = 5, tf = 0, unguarded = 0;

        for (f = 0; f < 25; f++) {
            int count = !tf ? 7 : 5;

            tf = 0;
            if (count != old) {
                unguarded++;
                tf = 1;
            }
            old = count;
        }
        CHECK(unguarded > 10, "model: the unguarded loop should flood, %d respawns", unguarded);
    }

    // a normal spawn: the teleport bit flips, prediction stays on cg.snap
    // until the transition, which respawns once
    handled = predicted = 3;
    n = RespawnsBetween(3, 4, 1, 25, &handled, &predicted);
    CHECK(n == 0, "normal spawn: %d respawns before the transition", n);
    n = Transition(4, &handled, &predicted);
    CHECK(n == 1, "normal spawn: %d respawns at the transition, want 1", n);
    n = RespawnsBetween(4, 4, 0, 25, &handled, &predicted);
    CHECK(n == 0 && handled == 4, "normal spawn: %d respawns after, handled %d", n, handled);

    // two spawns in two snapshots in a row: each respawns
    n = RespawnsBetween(4, 5, 1, 5, &handled, &predicted) + Transition(5, &handled, &predicted);
    n += RespawnsBetween(5, 6, 1, 5, &handled, &predicted) + Transition(6, &handled, &predicted);
    CHECK(n == 2, "spawns in a row: %d respawns, want 2", n);

    // a team change clears the playerState: the count restarts lower, still a spawn
    handled = predicted = 9;
    n = RespawnsBetween(9, 1, 1, 5, &handled, &predicted) + Transition(1, &handled, &predicted);
    CHECK(n == 1, "team change (9 -> 1): %d respawns, want 1", n);
    n = RespawnsBetween(1, 0, 1, 5, &handled, &predicted) + Transition(0, &handled, &predicted);
    CHECK(n == 1, "to spectator (1 -> 0): %d respawns, want 1", n);
}

static void TestFloodScore(void) {
    const float limit = 10.0f;  // sv_floodProtect's default
    float score;
    int i, dropped;

    // the old int score stood still with commands 1-999 ms apart
    {
        int old = 5;

        old = (int)((float)old + 1.0f - 500.0f / 1000.0f);
        CHECK(old == 5, "model: the old int score should freeze, %d", old);
    }

    // 1-999 ms apart the score now moves: two a second rise, one every 2 s falls
    score = SV_FloodScore(5.0f, 500);
    CHECK(score > 5.4f && score < 5.6f, "500 ms: score %.3f, want 5.5", score);
    score = SV_FloodScore(5.0f, 2000);
    CHECK(score > 3.9f && score < 4.1f, "2000 ms: score %.3f, want 4", score);
    CHECK(SV_FloodScore(0.0f, 60000) == 0.0f, "a long pause clamps at 0");

    // a burst in one frame drops on about the limit's command
    score = 0.0f;
    for (i = 1, dropped = 0; i <= 20 && !dropped; i++) {
        score = SV_FloodScore(score, i == 1 ? 60000 : 0);  // the first after a pause
        dropped = limit <= score ? i : 0;
    }
    CHECK(dropped == 11, "burst: dropped on command %d, want 11 (the first scores 0 after a pause)", dropped);

    // one command a second (the scoreboard's "score" poll) never drops
    score = SV_FloodScore(0.0f, 100000);
    for (i = 0, dropped = 0; i < 3600; i++) {
        score = SV_FloodScore(score, 1001);
        dropped |= limit <= score;
    }
    CHECK(!dropped, "one a second for an hour dropped, score %.3f", score);

    // ten a second (the R-05 loop, spread over frames) drops within seconds;
    // the old int score never did
    score = 0.0f;
    for (i = 1, dropped = 0; i <= 200 && !dropped; i++) {
        score = SV_FloodScore(score, 100);
        dropped = limit <= score ? i : 0;
    }
    CHECK(dropped > 0 && dropped < 20, "ten a second: dropped on command %d", dropped);

    // a burst, then quiet: the score is back to 0 within sv_floodProtect seconds
    score = 9.0f;
    score = SV_FloodScore(score, 10000);
    CHECK(score <= 0.0f, "after 10 s quiet: score %.3f, want 0", score);
}

int main(void) {
    TestRespawnGuard();
    TestFloodScore();
    if (failures) {
        printf("flood/respawn regression: %d failures\n", failures);
        return 1;
    }
    printf("flood/respawn regression: ok\n");
    return 0;
}
