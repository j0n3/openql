// Olympics, aim events on targets (g_oly_generic.c spawns them from the station
// file): flick rail, run and rail, skeet, lightning tracking, rockets at a
// moving target, long rail, the flying target.
// Empty until O-32: add each event's frame function here and a line in
// olyEventsAim[] above OLY_EVENTS_END.

#include "g_olympics_local.h"

/*
==============================================================================
The table: one line per event, OLY_EVENTS_END last
==============================================================================
*/

const olyEvent_t olyEventsAim[] = {
    OLY_EVENTS_END
};
