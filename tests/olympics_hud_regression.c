/*
 * Olympics HUD: the cgame decides from the serverinfo whether Olympics is on,
 * which race HUD items it hides then, whether it shows ready-up, and how the
 * scoreboard prints a round mark. From the repository root:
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
#include <string.h>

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

    /* Ready-up only starts a match; Olympics rounds start on their own. */
    assert(CG_ReadyUpShown(qfalse));
    assert(!CG_ReadyUpShown(qtrue));

    /* Marks come in thousandths of the event's unit; the unit is unknown here. */
    {
        char buf[32];

        CG_OlympicsFormatMark(8123, buf, sizeof(buf));
        assert(!strcmp(buf, "8.123"));
        CG_OlympicsFormatMark(8120, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12"));
        CG_OlympicsFormatMark(8100, buf, sizeof(buf));
        assert(!strcmp(buf, "8.1"));
        CG_OlympicsFormatMark(7000, buf, sizeof(buf));
        assert(!strcmp(buf, "7"));
        CG_OlympicsFormatMark(0, buf, sizeof(buf));
        assert(!strcmp(buf, "0"));
        CG_OlympicsFormatMark(12, buf, sizeof(buf));
        assert(!strcmp(buf, "0.012"));
        CG_OlympicsFormatMark(125340, buf, sizeof(buf));
        assert(!strcmp(buf, "125.34"));
        /* No mark: OLY_NO_SCORE in PERS_SCORE, -1 in scores_race. */
        CG_OlympicsFormatMark(0x7fffffff, buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsFormatMark(-1, buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsFormatMark(8123, buf, 4);
        assert(!strcmp(buf, "8.1"));
    }

    printf("olympics hud regression OK\n");
    return 0;
}
