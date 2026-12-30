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

    /* oly_cur (CS_OLY_CUR): event\unit\decimals\higherIsBetter\phase\title */
    {
        cgOlympicsCur_t cur;

        assert(CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur));
        assert(!strcmp(cur.event, "longjump") && !strcmp(cur.unit, "m") && cur.decimals == 2);
        assert(cur.higherIsBetter && !strcmp(cur.phase, "active") && !strcmp(cur.title, "Long jump"));
        assert(CG_OlympicsParseCur("sprint\\s\\3\\0\\intro\\Sprint final", &cur));
        assert(!cur.higherIsBetter && cur.decimals == 3 && !strcmp(cur.title, "Sprint final"));
        /* the title is optional; an empty unit is allowed */
        assert(CG_OlympicsParseCur("platforms\\\\0\\1\\podium", &cur));
        assert(!strcmp(cur.unit, "") && cur.decimals == 0 && !strcmp(cur.phase, "podium") && !cur.title[0]);
        /* empty, short or bad strings: no event, and nothing left over */
        assert(!CG_OlympicsParseCur("", &cur) && !cur.event[0]);
        assert(!CG_OlympicsParseCur(NULL, &cur));
        assert(!CG_OlympicsParseCur("longjump\\m\\2\\1", &cur));
        assert(!CG_OlympicsParseCur("\\m\\2\\1\\active", &cur));
        assert(!CG_OlympicsParseCur("longjump\\m\\4\\1\\active", &cur));
        assert(!CG_OlympicsParseCur("longjump\\m\\x\\1\\active", &cur));
        assert(!CG_OlympicsParseCur("longjump\\m\\2\\yes\\active", &cur) && !cur.event[0]);
        /* fields too long for the struct are cut, not overflowed */
        assert(CG_OlympicsParseCur("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\\m\\2\\1\\active", &cur));
        assert(strlen(cur.event) == sizeof(cur.event) - 1);
    }

    /* marks with the event's unit and decimals, cut as the server shows them */
    {
        cgOlympicsCur_t cur;
        char buf[32];

        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsFormatCurMark(8123, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12 m"));
        CG_OlympicsFormatCurMark(8129, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12 m"));  /* cut, not rounded: the server's 8.12 */
        CG_OlympicsFormatCurMark(8000, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "8.00 m"));
        CG_OlympicsFormatCurMark(0x7fffffff, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsFormatCurMark(-1, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active\\Sprint final", &cur);
        CG_OlympicsFormatCurMark(12045, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "12.045 s"));
        CG_OlympicsParseCur("icefall\\s\\1\\1\\active\\Ice platform", &cur);
        CG_OlympicsFormatCurMark(31260, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "31.2 s"));
        CG_OlympicsParseCur("platforms\\platforms\\0\\1\\active\\Colour platforms", &cur);
        CG_OlympicsFormatCurMark(7000, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "7 platforms"));
        CG_OlympicsParseCur("x\\\\2\\1\\active", &cur);
        CG_OlympicsFormatCurMark(8123, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12"));  /* no unit, no trailing space */
        /* no event known: the plain number, as before */
        CG_OlympicsFormatCurMark(8120, NULL, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12"));
        memset(&cur, 0, sizeof(cur));
        CG_OlympicsFormatCurMark(8120, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "8.12"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsFormatCurMark(8123, &cur, buf, 5);
        assert(!strcmp(buf, "8.12"));
    }

    /* the scoreboard header */
    {
        cgOlympicsCur_t cur;
        char buf[64];

        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsHeader(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics: Long jump"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\practice\\Long jump", &cur);
        CG_OlympicsHeader(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics: Long jump (practice)"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active", &cur);
        CG_OlympicsHeader(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics: longjump"));  /* no title: the event's name */
        CG_OlympicsHeader(NULL, buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics"));
        CG_OlympicsParseCur("", &cur);
        CG_OlympicsHeader(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics"));
    }

    /* O-18: the loading screen names the mode */
    assert(!strcmp(CG_OlympicsGametypeName(qtrue, "Race"), "Olympics"));
    assert(!strcmp(CG_OlympicsGametypeName(qfalse, "Race"), "Race"));
    assert(!strcmp(CG_OlympicsGametypeName(qfalse, "Free For All"), "Free For All"));

    /* O-19: so does the join menu (intro.menu, CG_GAME_TYPE_MAP), from serverinfo */
    {
        char buf[64];

        CG_OlympicsGametypeMap(qtrue, "", "Race", "Olympics Stadium (prototype)", buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics - Olympics Stadium (prototype)"));
        CG_OlympicsGametypeMap(qfalse, "", "Race", "Olympics Stadium (prototype)", buf, sizeof(buf));
        assert(!strcmp(buf, "Race - Olympics Stadium (prototype)"));
        CG_OlympicsGametypeMap(qtrue, "", "Race", "x", buf, 6);
        assert(!strcmp(buf, "Olymp"));
        /* O-26: with the physics the server runs; not off Olympics, nor when unknown */
        CG_OlympicsGametypeMap(qtrue, "CPM", "Race", "Olympics Stadium", buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics CPM - Olympics Stadium"));
        CG_OlympicsGametypeMap(qtrue, "VQ3", "Race", "Olympics Stadium", buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics VQ3 - Olympics Stadium"));
        CG_OlympicsGametypeMap(qfalse, "CPM", "Race", "Olympics Stadium", buf, sizeof(buf));
        assert(!strcmp(buf, "Race - Olympics Stadium"));
        CG_OlympicsGametypeMap(qtrue, NULL, "Race", "Olympics Stadium", buf, sizeof(buf));
        assert(!strcmp(buf, "Olympics - Olympics Stadium"));
    }

    /* O-26: the physics from the serverinfo, as players see it */
    {
        char phys[8];

        CG_OlympicsPhysicsFromServerinfo("\\g_gametype\\2\\oly_enable\\1\\oly_physics\\cpm", phys, sizeof(phys));
        assert(!strcmp(phys, "CPM"));
        CG_OlympicsPhysicsFromServerinfo("\\oly_physics\\vq3\\g_gametype\\2", phys, sizeof(phys));
        assert(!strcmp(phys, "VQ3"));
        CG_OlympicsPhysicsFromServerinfo("\\oly_physics\\VQ3", phys, sizeof(phys));
        assert(!strcmp(phys, "VQ3"));
        /* a server from before O-26, or a value this cgame does not know: nothing */
        CG_OlympicsPhysicsFromServerinfo("\\g_gametype\\2\\oly_enable\\1", phys, sizeof(phys));
        assert(!strcmp(phys, ""));
        CG_OlympicsPhysicsFromServerinfo("\\oly_physics\\vql", phys, sizeof(phys));
        assert(!strcmp(phys, ""));
    }

    /* O-18: the HUD line, title and phase; nothing while idle or with no event */
    {
        cgOlympicsCur_t cur;
        char buf[64];

        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "Long jump - competition"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\practice\\Long jump", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "Long jump - practice"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\intro\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "Sprint - intro"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\podium\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "Sprint - podium"));
        /* no title: the event's name */
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "sprint - competition"));
        /* a phase this cgame does not know: the title alone */
        CG_OlympicsParseCur("sprint\\s\\3\\0\\overtime\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, "Sprint"));
        /* idle (between rounds), no event, Olympics off: no line */
        CG_OlympicsParseCur("sprint\\s\\3\\0\\idle\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsParseCur("", &cur);
        CG_OlympicsHudLine(&cur, "", buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsHudLine(NULL, "", buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        /* cut to the buffer, never overflowed */
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsHudLine(&cur, "", buf, 6);
        assert(!strcmp(buf, "Long "));
        /* O-26: the physics after the phase; not on an idle round */
        CG_OlympicsHudLine(&cur, "CPM", buf, sizeof(buf));
        assert(!strcmp(buf, "Long jump - competition (CPM)"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\intro\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "VQ3", buf, sizeof(buf));
        assert(!strcmp(buf, "Sprint - intro (VQ3)"));
        CG_OlympicsHudLine(&cur, NULL, buf, sizeof(buf));
        assert(!strcmp(buf, "Sprint - intro"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\idle\\Sprint", &cur);
        CG_OlympicsHudLine(&cur, "VQ3", buf, sizeof(buf));
        assert(!strcmp(buf, ""));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        CG_OlympicsHudLine(&cur, "CPM", buf, 12);
        assert(!strcmp(buf, "Long jump -"));
    }

    /* O-40: the phase's countdown in the HUD's top box, from the end the
     * server publishes in CS_OLY_CUR (its clock is the cgame's cg.time) */
    {
        cgOlympicsCur_t cur;
        char buf[64];

        assert(CG_OlympicsParseCur("longjump\\m\\2\\1\\practice\\Long jump\\61000\\", &cur));
        assert(cur.end == 61000 && !cur.heat);
        assert(CG_OlympicsCountdown(&cur, 19000, buf, sizeof(buf)) == 42);
        assert(!strcmp(buf, "PRACTICE 0:42"));
        /* rounded up: 41.001 s left is still 0:42 */
        assert(CG_OlympicsCountdown(&cur, 19999, buf, sizeof(buf)) == 42);
        assert(CG_OlympicsCountdown(&cur, 20000, buf, sizeof(buf)) == 41);
        /* past the end (the next phase is on its way): 0:00, never negative */
        assert(CG_OlympicsCountdown(&cur, 70000, buf, sizeof(buf)) == 0);
        assert(!strcmp(buf, "PRACTICE 0:00"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump\\200000\\", &cur);
        assert(CG_OlympicsCountdown(&cur, 110000, buf, sizeof(buf)) == 90);
        assert(!strcmp(buf, "COMPETITION 1:30"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\intro\\Long jump\\15000\\", &cur);
        CG_OlympicsCountdown(&cur, 3000, buf, sizeof(buf));
        assert(!strcmp(buf, "INTRO 0:12"));
        CG_OlympicsParseCur("longjump\\m\\2\\1\\podium\\Long jump\\10000\\", &cur);
        CG_OlympicsCountdown(&cur, 2000, buf, sizeof(buf));
        assert(!strcmp(buf, "PODIUM 0:08"));
        /* paused: the time left stands still, whatever the clock says */
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump\\-42000\\", &cur);
        assert(CG_OlympicsCountdown(&cur, 999999, buf, sizeof(buf)) == 42);
        assert(!strcmp(buf, "COMPETITION 0:42 (PAUSED)"));
        /* heats: the heat's clock, and its countdown to GO */
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active\\Sprint final\\50000\\2/3/1", &cur);
        assert(cur.heat == 2 && cur.heats == 3 && cur.heatRunning);
        CG_OlympicsCountdown(&cur, 36000, buf, sizeof(buf));
        assert(!strcmp(buf, "HEAT 2/3 0:14"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active\\Sprint final\\50000\\3/3/0", &cur);
        CG_OlympicsCountdown(&cur, 47500, buf, sizeof(buf));
        assert(!strcmp(buf, "HEAT 3/3 GO IN 0:03"));
        /* a bad heat field is no heat */
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active\\Sprint final\\50000\\4/3/1", &cur);
        assert(!cur.heat);
        /* no countdown: a server before O-40, no end, idle, unknown phase, no event */
        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump", &cur);
        assert(CG_OlympicsCountdown(&cur, 0, buf, sizeof(buf)) == -1 && !buf[0]);
        CG_OlympicsParseCur("longjump\\m\\2\\1\\idle\\Long jump\\0\\", &cur);
        assert(CG_OlympicsCountdown(&cur, 0, buf, sizeof(buf)) == -1 && !buf[0]);
        CG_OlympicsParseCur("longjump\\m\\2\\1\\overtime\\Long jump\\5000\\", &cur);
        assert(CG_OlympicsCountdown(&cur, 0, buf, sizeof(buf)) == -1 && !buf[0]);
        assert(CG_OlympicsCountdown(NULL, 0, buf, sizeof(buf)) == -1 && !buf[0]);
        /* long rounds: minutes and seconds */
        CG_OlympicsParseCur("bhopcurve\\s\\3\\0\\active\\Bunny hop\\181000\\", &cur);
        CG_OlympicsCountdown(&cur, 1000, buf, sizeof(buf));
        assert(!strcmp(buf, "COMPETITION 3:00"));
        /* cut to the buffer */
        CG_OlympicsCountdown(&cur, 1000, buf, 6);
        assert(!strcmp(buf, "COMPE"));
    }

    /* O-40: the scoreboard's mark heading and record line */
    {
        cgOlympicsCur_t cur;
        cgOlympicsBoard_t board;
        char buf[96];

        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump\\1\\", &cur);
        CG_OlympicsMarkHeading(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "MARK (m)"));
        CG_OlympicsParseCur("sprint\\s\\3\\0\\active\\Sprint\\1\\", &cur);
        CG_OlympicsMarkHeading(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "TIME (s)"));
        CG_OlympicsParseCur("pentathlon\\points\\0\\1\\podium\\Pentathlon\\1\\", &cur);
        CG_OlympicsMarkHeading(&cur, buf, sizeof(buf));
        assert(!strcmp(buf, "POINTS"));
        CG_OlympicsMarkHeading(NULL, buf, sizeof(buf));
        assert(!strcmp(buf, "MARK"));

        CG_OlympicsParseCur("longjump\\m\\2\\1\\active\\Long jump\\1\\", &cur);
        assert(CG_OlympicsParseBoard("1\\0\\8456\\Ann\\0\\0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Record 8.45 m  Ann^7"));
        assert(CG_OlympicsParseBoard("1\\2\\8456\\Ann\\0\\0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Record 8.45 m  Ann^7 (unverified)"));
        /* O-53: a flagged record is shown under review */
        assert(CG_OlympicsParseBoard("1\\6\\8456\\Ann\\0\\0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Record 8.45 m  Ann^7 (unverified) ^3(under review)"));
        assert(CG_OlympicsParseBoard("1\\4\\8456\\Ann\\0\\0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "Record 8.45 m  Ann^7 ^3(under review)"));
        assert(CG_OlympicsParseBoard("1\\0\\-\\\\0\\0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "No record yet"));
        /* team events keep no records */
        assert(CG_OlympicsParseBoard("1\\1\\-\\\\0\\0\\1 0 41000 - 2 0", &board));
        CG_OlympicsRecordLine(&board, &cur, buf, sizeof(buf));
        assert(!strcmp(buf, "") && board.numRows == 1 && board.rows[0].team == 2);
    }

    /* O-18: Olympics flags are drawn where the game put them, not spun or
     * hidden as race checkpoints; only in Olympics, and only when tagged */
    assert(CG_OlympicsStaticFlag(qtrue, OLY_FLAG_STATIC));
    assert(CG_OlympicsStaticFlag(qtrue, OLY_FLAG_GENERIC1));
    assert(CG_OlympicsStaticFlag(qtrue, OLY_LANDMARK_GENERIC1));
    assert(!CG_OlympicsStaticFlag(qfalse, OLY_FLAG_GENERIC1));
    assert(!CG_OlympicsStaticFlag(qtrue, 0));
    assert(!CG_OlympicsStaticFlag(qtrue, 1)); /* a race flag with no pedestal */

    /* O-18: the landing flag takes the map's opaque shader; with no such
     * shader (0, as trap_R_RegisterShader returns on other maps) the model
     * keeps its own */
    assert(CG_OlympicsFlagShader(qtrue, OLY_LANDMARK_GENERIC1, 42, 43) == 42);
    assert(CG_OlympicsFlagShader(qtrue, OLY_LANDMARK_GENERIC1, 0, 43) == 0);
    assert(CG_OlympicsFlagShader(qfalse, OLY_LANDMARK_GENERIC1, 42, 43) == 0);
    assert(CG_OlympicsFlagShader(qtrue, 0, 42, 43) == 0);
    assert(CG_OlympicsFlagShader(qtrue, OLY_FLAG_NOPEDESTAL | OLY_FLAG_STATIC, 42, 43) == 0);

    /* O-19: the station flags take the map's opaque white shader, and keep
     * the stock one on maps without it */
    assert(CG_OlympicsFlagShader(qtrue, OLY_FLAG_GENERIC1, 42, 43) == 43);
    assert(CG_OlympicsFlagShader(qtrue, OLY_FLAG_GENERIC1, 42, 0) == 0);
    assert(CG_OlympicsFlagShader(qfalse, OLY_FLAG_GENERIC1, 42, 43) == 0);
    assert(CG_OlympicsFlagShader(qtrue, OLY_FLAG_WHITE, 42, 43) == 43);

    /* O-48: the announcer's queue. Phrases play one at a time, in order; a
     * repeat or a phrase already waiting is dropped; old news is dropped; the
     * countdown clears what waits; tokens are file names */
    {
        cgOlyAnnQueue_t q;
        char t[CG_OLY_ANN_TOKEN], lang[16];
        unsigned char wav[64];

        memset(&q, 0, sizeof(q));
        assert(CG_OlyAnnValidToken("ev_longjump"));
        assert(!CG_OlyAnnValidToken(""));
        assert(!CG_OlyAnnValidToken("../x"));
        assert(!CG_OlyAnnValidToken("Go"));
        assert(!CG_OlyAnnValidToken("a_token_far_too_long_for_a_file_"));
        assert(CG_OlyAnnPush(&q, "next_event", 1000));
        assert(CG_OlyAnnPush(&q, "ev_longjump", 1000));
        assert(!CG_OlyAnnPush(&q, "ev_longjump", 1000));   /* waiting already */
        assert(!CG_OlyAnnPush(&q, "../../x", 1000));
        assert(CG_OlyAnnPop(&q, 1000, t, sizeof(t)) && !strcmp(t, "next_event"));
        CG_OlyAnnPlaying(&q, 1000, 800);
        assert(!CG_OlyAnnPop(&q, 1500, t, sizeof(t)));     /* still speaking */
        assert(CG_OlyAnnPop(&q, 1000 + 800 + CG_OLY_ANN_GAP, t, sizeof(t)) && !strcmp(t, "ev_longjump"));
        CG_OlyAnnPlaying(&q, 2000, 900);
        assert(!CG_OlyAnnPush(&q, "ev_longjump", 3000));   /* heard a moment ago */
        assert(CG_OlyAnnPush(&q, "ev_longjump", 1000 + CG_OLY_ANN_REPEAT + 1));
        assert(CG_OlyAnnPush(&q, "practice", 3600));
        assert(CG_OlyAnnPush(&q, "three", 3700));          /* urgent: the rest goes */
        assert(q.count == 1);
        assert(CG_OlyAnnPop(&q, 3700, t, sizeof(t)) && !strcmp(t, "three"));
        CG_OlyAnnPlaying(&q, 3700, 400);
        assert(CG_OlyAnnPush(&q, "results", 5000));
        assert(!CG_OlyAnnPop(&q, 5000 + CG_OLY_ANN_MAX_AGE + 1, t, sizeof(t)));  /* old news */
        assert(q.count == 0);
        for (int i = 0; i < CG_OLY_ANN_QUEUE; i++) {
            char name[8];

            snprintf(name, sizeof(name), "p%d", i);
            assert(CG_OlyAnnPush(&q, name, 20000));
        }
        assert(!CG_OlyAnnPush(&q, "one_more", 20000));     /* full */

        CG_OlyAnnLang("es", lang, sizeof(lang));
        assert(!strcmp(lang, "es"));
        CG_OlyAnnLang("ES_es", lang, sizeof(lang));
        assert(!strcmp(lang, "es"));
        CG_OlyAnnLang("../en", lang, sizeof(lang));
        assert(!strcmp(lang, "en"));
        CG_OlyAnnLang("", lang, sizeof(lang));
        assert(!strcmp(lang, "en"));
        CG_OlyAnnLang("abcdefghijk", lang, sizeof(lang));
        assert(!strcmp(lang, "en"));

        /* a 22 kHz mono 16 bit WAV: 44100 bytes a second, 22050 bytes of data */
        memset(wav, 0, sizeof(wav));
        memcpy(wav, "RIFF", 4);
        memcpy(wav + 8, "WAVEfmt ", 8);
        wav[16] = 16;
        wav[20] = 1; wav[22] = 1;
        wav[24] = 0x22; wav[25] = 0x56;              /* 22050 */
        wav[28] = 0x44; wav[29] = 0xac;              /* 44100 */
        wav[32] = 2; wav[34] = 16;
        memcpy(wav + 36, "data", 4);
        wav[40] = 0x22; wav[41] = 0x56;              /* 22050 bytes */
        assert(CG_OlyWavMsec(wav, 44, 44 + 22050) == 500);
        assert(CG_OlyWavMsec(wav, 44, 44 + 4410) == 100);  /* a short file: to its end */
        assert(CG_OlyWavMsec(wav, 36, 44 + 22050) == 500); /* data past what was read */
        assert(CG_OlyWavMsec((const unsigned char *)"RIFX", 4, 100) == -1);
    }

    printf("olympics hud regression OK\n");
    return 0;
}
