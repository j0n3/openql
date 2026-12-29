#ifndef CG_RESPAWN_H
#define CG_RESPAWN_H

/*
    R-05: when does a change of PERS_SPAWN_COUNT in the predicted playerState
    mean a respawn the cgame has not handled yet (CG_Respawn: the race reset,
    raceinit and specresp sent to the server)?

    The predicted playerState comes from cg.nextSnap when neither snapshot
    teleported, else from cg.snap, and CG_Respawn itself sets
    cg.thisFrameTeleport. So when the server spawned a client twice in one
    frame (the teleport bit flipped twice, the count stepped twice), the
    prediction swapped between the two snapshots' counts every frame and each
    swap looked like a new spawn: a dozen client commands per snapshot at
    com_maxfps 1000, and the server dropped the client for flooding.

    A count is acted on once: not when it is the one handled last, and not
    when prediction merely fell back from the newer snapshot (whose count was
    handled) to the older one. Any other change is a spawn, a smaller count
    too (ClientBegin clears the playerState, so a team change restarts it).

    count, oldCount: this and the previous predicted playerState's count.
    handled: the count handled last; updated when this returns 1.
    haveNext, snapCount, nextCount: whether cg.nextSnap is set, and the counts
    in cg.snap and cg.nextSnap.

    Plain C on ints, so tests/cgame_respawn_regression.c can run it.
*/
static ID_INLINE int CG_NewSpawnCount(int count, int oldCount, int *handled, int haveNext, int snapCount,
                                      int nextCount) {
    if (count == oldCount || count == *handled) {
        return 0;
    }
    if (haveNext && count == snapCount && *handled == nextCount) {
        return 0;  // back on the older snapshot after handling the newer one's spawn
    }
    *handled = count;
    return 1;
}

#endif
