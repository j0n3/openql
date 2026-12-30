// Olympics, arena events: the ice platform (last one standing), with its bot
// pilot (O-51). New arena events go here: their frame function, a pilot and
// a line in olyEventsArena[].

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
Bot pilot (O-51)
==============================================================================
*/

#define OLY_BOT_ICEFALL_HUNT   224.0f  // an opponent this close is worth a push ...
#define OLY_BOT_ICEFALL_EDGE    32.0f  // ... if it is no nearer the middle than the bot, give or take this
#define OLY_BOT_ICEFALL_CHASE  200.0f  // the slide at an opponent
#define OLY_BOT_ICEFALL_HOME   160.0f  // the slide back to the middle, at most
#define OLY_BOT_ICEFALL_REACH   64.0f  // the gauntlet reaches this far (centre to centre)

// Ice platform: the platform is slick, so the bot wishes along the
// difference between the velocity it has and the one it wants. It keeps to
// the middle (the rings sink from the outside), and goes for the nearest
// opponent close by that is no nearer the middle than itself, facing it,
// with the gauntlet out to push it off.
static void OLY_BotIceFall(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw) {
    const float *o = ent->client->ps.origin, *v = ent->client->ps.velocity, *c = oly.station.start.origin;
    float want[2], dx = c[0] - o[0], dy = c[1] - o[1], home = sqrt(dx * dx + dy * dy), best = OLY_BOT_ICEFALL_HUNT;
    float wishYaw, face, frameSec = level.frametime > 0 ? level.frametime / 1000.0f : 0.05f;
    gentity_t *target = NULL;
    int i, move;

    if (oc->out) {
        return;
    }
    for (i = 0; i < level.maxclients; i++) {
        gentity_t *e = &g_entities[i];
        const float *p;
        float d, h;

        if (e == ent || !OLY_IsPlaying(e) || e->client->ps.pm_type != PM_NORMAL || olyClients[i].out) {
            continue;
        }
        p = e->client->ps.origin;
        d = sqrt((p[0] - o[0]) * (p[0] - o[0]) + (p[1] - o[1]) * (p[1] - o[1]));
        h = sqrt((p[0] - c[0]) * (p[0] - c[0]) + (p[1] - c[1]) * (p[1] - c[1]));
        if (d < best && h + OLY_BOT_ICEFALL_EDGE >= home) {
            best = d;
            target = e;
        }
    }
    if (target) {
        const float *p = target->client->ps.origin;

        face = RAD2DEG(atan2(p[1] - o[1], p[0] - o[0]));
        want[0] = cos(DEG2RAD(face)) * OLY_BOT_ICEFALL_CHASE;
        want[1] = sin(DEG2RAD(face)) * OLY_BOT_ICEFALL_CHASE;
        if (best < OLY_BOT_ICEFALL_REACH) {
            ucmd->buttons |= BUTTON_ATTACK;
        }
    } else {
        float s = home * 2 < OLY_BOT_ICEFALL_HOME ? home * 2 : OLY_BOT_ICEFALL_HOME;

        face = oly.station.start.yaw;
        want[0] = home > 1 ? dx / home * s : 0;
        want[1] = home > 1 ? dy / home * s : 0;
    }
    wishYaw = face;
    move = OLY_BotSlickSteer(v, want, ent->client->ps.speed, frameSec, &wishYaw);
    // the wish, seen from where the bot faces: forward and right keys
    ucmd->forwardmove = (signed char)(move * cos(DEG2RAD(wishYaw - face)));
    ucmd->rightmove = (signed char)(-move * sin(DEG2RAD(wishYaw - face)));
    *yaw = face;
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
     .format = OLY_FMT_ELIM, .roundTime = 90, .noRecords = qtrue, .bot = OLY_BotIceFall},
    OLY_EVENTS_END
};
