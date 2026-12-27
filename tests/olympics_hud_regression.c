/*
 * Olympics HUD: the cgame decides from the serverinfo whether Olympics is on,
 * and which race HUD items it hides then. From the repository root:
 *
 * b=build/release-darwin-arm64/baseq3   (or build/release-linux-x86_64/baseq3)
 * cc -DCGAME tests/olympics_hud_regression.c "$b"/qcommon/q_{math,shared}.o -lm \
 *    -o build/olympics-hud-test && build/olympics-hud-test
 */
#include "../code/qcommon/q_shared.h"
#include "../code/game/bg_public.h"
#include "../code/cgame/cg_olympics.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void QDECL Com_Error(int level, const char *error, ...) {
    (void)level;
    fprintf(stderr, "Com_Error: %s\n", error);
    abort();
}

void QDECL Com_Printf(const char *msg, ...) {
    (void)msg;
}

int main(void) {
    /* Olympics runs on race with oly_enable set, like OLY_Enabled() in the game. */
    assert(CG_OlympicsFromServerinfo("\\g_gametype\\2\\oly_enable\\1\\sv_hostname\\x"));
    assert(CG_OlympicsFromServerinfo("\\oly_enable\\1\\g_gametype\\2"));
    /* Plain race, other gametypes and old servers without the cvar stay as they are. */
    assert(!CG_OlympicsFromServerinfo("\\g_gametype\\2\\oly_enable\\0"));
    assert(!CG_OlympicsFromServerinfo("\\g_gametype\\2"));
    assert(!CG_OlympicsFromServerinfo("\\g_gametype\\0\\oly_enable\\1"));
    assert(!CG_OlympicsFromServerinfo("\\g_gametype\\4\\oly_enable\\1"));
    assert(!CG_OlympicsFromServerinfo(""));

    /* The race box in the stock HUD menus: raceBackground1..3, raceStatus, raceTimes. */
    assert(CG_OlympicsHidesHudItem("raceBackground1"));
    assert(CG_OlympicsHidesHudItem("raceBackground3"));
    assert(CG_OlympicsHidesHudItem("raceStatus"));
    assert(CG_OlympicsHidesHudItem("raceTimes"));
    assert(CG_OlympicsHidesHudItem("RaceTimes"));
    assert(!CG_OlympicsHidesHudItem("scoreBox"));
    assert(!CG_OlympicsHidesHudItem("speedometer"));
    assert(!CG_OlympicsHidesHudItem("trace"));
    assert(!CG_OlympicsHidesHudItem(""));
    assert(!CG_OlympicsHidesHudItem(NULL));

    printf("olympics hud regression OK\n");
    return 0;
}
