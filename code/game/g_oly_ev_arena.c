// Olympics, arena events: the ice platform (last one standing). New arena
// events go here: their frame function and a line in olyEventsArena[].

#include "g_olympics_local.h"

/*
==============================================================================
Events
==============================================================================
*/

// Ice platform: falling into the lava (or off the platform) is out; in
// practice it only puts the player back on the platform.
static void OLY_IceFall(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed) {
    if (!oly.hasStation || oc->out) {
        return;
    }
    if (ent->waterlevel > 0 || ent->client->ps.origin[2] < oly.station.start.origin[2] - 160) {
        if (oly.phase == OLY_PHASE_ACTIVE) {
            OLY_Eliminate(ent, oc);
        } else {
            ClientSpawn(ent);
        }
    }
}

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsArena[] = {
    {.name = "icefall", .category = "arena", .title = "Ice platform",
     .brief = "Last one standing: push the others into the lava.",
     .rules = "Last one standing. Push the others into the lava with the gauntlet; the platform shrinks.",
     .version = 1, .higherIsBetter = qtrue, .mapScoped = qtrue, .weapon = WP_GAUNTLET, .unit = "s",
     .frame = OLY_IceFall, .station = OLY_STATION_REQUIRED, .courseRules = qtrue, .decimals = 1,
     .format = OLY_FMT_ELIM, .roundTime = 90, .noRecords = qtrue},
    OLY_EVENTS_END
};
