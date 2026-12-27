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

#endif
