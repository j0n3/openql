#ifndef CG_OLYMPICS_H
#define CG_OLYMPICS_H

// Olympics is a server mode on top of race (code/game/g_gametype_olympics.c).
// The server publishes oly_enable in the serverinfo, so the cgame needs no
// extra protocol: Olympics is on when the gametype is race and oly_enable is
// set, the same test as OLY_Enabled() in the game.
// Needs q_shared.h and bg_public.h.

static ID_INLINE qboolean CG_OlympicsFromServerinfo(const char *info) {
    return atoi(Info_ValueForKey(info, "g_gametype")) == GT_RACE &&
           atoi(Info_ValueForKey(info, "oly_enable")) != 0;
}

// The race box in the stock HUD menus (hud, min_hud, comp_hud) is drawn by
// items named raceBackground1..3, raceStatus and raceTimes. Olympics hides them.
static ID_INLINE qboolean CG_OlympicsHidesHudItem(const char *name) {
    return name && !Q_stricmpn(name, "race", 4) ? qtrue : qfalse;
}

// Ready-up only ends the warmup and starts a match. Olympics rounds start on
// their own, so the cgame shows no "Press F3 to ready yourself" and no ready
// arrows on the scoreboard there.
static ID_INLINE qboolean CG_ReadyUpShown(qboolean olympics) {
    return olympics ? qfalse : qtrue;
}

// In Olympics the race score is the player's best mark of the round, in
// thousandths of the event's unit (metres, m/s, seconds or platforms), and
// 0x7fffffff (-1 in scores_race) when there is none. The cgame does not know
// the event, so it prints the plain number without trailing zeros:
// 8123 -> "8.123", 8100 -> "8.1", 7000 -> "7", no mark -> "".
static ID_INLINE void CG_OlympicsFormatMark(int score, char *buf, int size) {
    int frac, digits;

    if (score < 0 || score == 0x7fffffff) {
        Com_sprintf(buf, size, "%s", "");
        return;
    }
    frac = score % 1000;
    if (!frac) {
        Com_sprintf(buf, size, "%d", score / 1000);
        return;
    }
    for (digits = 3; frac % 10 == 0; digits--) {
        frac /= 10;
    }
    Com_sprintf(buf, size, "%d.%0*d", score / 1000, digits, frac);
}

#endif
