// Olympics physics (O-26): oly_physics picks VQ3 or CPM movement for every
// event. At map start the game sets the preset's cvars (g_olympics_physics.h),
// keeps what they were, and puts them back when the map ends, so the next
// map (Olympics or not) starts from the factory's values again.
//
// The physics goes into every record key: the rules part of a key is
// "<physics>-<hash of the rule cvars>", so marks made with one physics never
// meet the other's. Marks saved before O-26 have the hash alone; the records
// module gives them the physics they were made with (OLYR_SetMigration).
//
// Clients predict with the server's physics: the pmove cvars reach them in
// CS_PMOVEINFO (G_SendPmoveInfo, CG_ParsePmoveParams), and PQL or VQL comes
// with the player state (PMF_PROMODE). oly_physics is in the serverinfo, so
// the HUD and the join menu can say which one the server runs.

#include "g_olympics_local.h"
#include "g_olympics_physics.h"

vmCvar_t oly_physics;

#define OLYP_MAX_SAVED 64

static struct {
    const olyPhysics_t *phys;  // the physics this map runs, NULL before OLYP_Apply
    int numSaved;
    char savedName[OLYP_MAX_SAVED][MAX_CVAR_VALUE_STRING];
    char savedValue[OLYP_MAX_SAVED][MAX_CVAR_VALUE_STRING];
} olyp;

void OLYP_RegisterCvars(void) {
    // latched: a new value applies at the next map, as the records it keys
    trap_Cvar_Register(&oly_physics, "oly_physics", OLY_PHYSICS_DEFAULT,
                       CVAR_ARCHIVE | CVAR_LATCH | CVAR_SERVERINFO);
}

static unsigned int OLYP_HashCvar(unsigned int h, const char *name, const char *value) {
    const char *p;

    for (p = name; *p; p++) {
        h = (h ^ (unsigned char)*p) * 16777619u;
    }
    h = (h ^ '=') * 16777619u;
    for (p = value; *p; p++) {
        h = (h ^ (unsigned char)*p) * 16777619u;
    }
    return (h ^ ';') * 16777619u;
}

// FNV-1a over "name=value;" of the first count rule cvars.
static unsigned int OLYP_HashRules(int count) {
    char value[MAX_CVAR_VALUE_STRING];
    unsigned int h = 2166136261u;
    int i;

    for (i = 0; i < count; i++) {
        trap_Cvar_VariableStringBuffer(olyRuleCvars[i], value, sizeof(value));
        h = OLYP_HashCvar(h, olyRuleCvars[i], value);
    }
    return h;
}

static void OLYP_Hash(int count, char *out, int size) {
    Com_sprintf(out, size, "%08x", OLYP_HashRules(count));
}

// The rules part of an event's record keys: "<physics>-<hash>", the hash of
// the rule cvars as they are now and of the round rules the event sets
// (O-44b, olyRoundRuleCvars: its slide floor, .slickAccel and
// .slickAccelSpeed), those only when not 0, so the keys of every other event
// are as before.
void OLYP_RulesHash(char *out, int size, float slickAccel, int slickAccelSpeed) {
    unsigned int h = OLYP_HashRules(OLY_NUM_RULES);

    if (slickAccel != 0) {
        h = OLYP_HashCvar(h, "pmove_SlickAccel", va("%g", slickAccel));
    }
    if (slickAccelSpeed != 0) {
        h = OLYP_HashCvar(h, "pmove_SlickAccelSpeed", va("%d", slickAccelSpeed));
    }
    Com_sprintf(out, size, "%s-%08x", olyp.phys ? olyp.phys->name : OLY_PHYSICS_DEFAULT, h);
}

// The same with the round rules as the server has them now: an event's
// marks are saved only while this matches its key's rules.
void OLYP_LiveRulesHash(char *out, int size) {
    char value[MAX_CVAR_VALUE_STRING];
    float accel;
    int speed;

    trap_Cvar_VariableStringBuffer(olyRoundRuleCvars[0], value, sizeof(value));
    accel = atof(value);
    trap_Cvar_VariableStringBuffer(olyRoundRuleCvars[1], value, sizeof(value));
    speed = atoi(value);
    OLYP_RulesHash(out, size, accel, speed);
}

const char *OLYP_Title(void) {
    return olyp.phys ? olyp.phys->title : "";
}

// The physics this map runs ("vq3" or "cpm").
const char *OLYP_Name(void) {
    return olyp.phys ? olyp.phys->name : OLY_PHYSICS_DEFAULT;
}

// Whether a record key is of an event played with the plasma gun or the
// grenade launcher (or of one this game does not know).
static qboolean OLYP_PlasmaOrGrenadeKey(const char *key) {
    char name[64];
    const olyEvent_t *ev;
    int weapons;

    Q_strncpyz(name, key, sizeof(name));
    if (strchr(name, '@')) {
        *strchr(name, '@') = '\0';
    }
    ev = OLY_FindEvent(name);
    if (!ev) {
        return qtrue;
    }
    weapons = (1 << ev->weapon) | ev->loadout.weapons;
    return (weapons & ((1 << WP_PLASMAGUN) | (1 << WP_GRENADE_LAUNCHER))) != 0;
}

// Map start: sets the preset of oly_physics and gives the rules part of this
// map's record keys.
void OLYP_Apply(char *rules, int size) {
    const olyPhysics_t *phys = OLY_FindPhysics(oly_physics.string);
    const olyPhysics_t *legacy;
    char legacyHash[16], o26Rules[32], value[MAX_CVAR_VALUE_STRING];
    qboolean weaponsChanged = qfalse;
    int i;

    OLYP_Restore();  // a second start without a shutdown: back to the factory's first
    if (!phys) {
        phys = OLY_FindPhysics(OLY_PHYSICS_DEFAULT);
        G_Printf("olympics: unknown oly_physics \"%s\" (vq3 or cpm), using %s\n", oly_physics.string, phys->name);
    }
    if (strcmp(oly_physics.string, phys->name)) {
        trap_Cvar_Set("oly_physics", phys->name);  // as the serverinfo shows it
        trap_Cvar_Update(&oly_physics);
    }

    // marks saved before O-26: the factory's physics, keyed by the old list alone
    OLYP_Hash(OLY_RULES_LEGACY, legacyHash, sizeof(legacyHash));
    trap_Cvar_VariableStringBuffer("pmove_AirControl", value, sizeof(value));
    legacy = OLY_LegacyPhysics(value);

    for (i = 0; i < phys->numCvars && olyp.numSaved < OLYP_MAX_SAVED; i++) {
        trap_Cvar_VariableStringBuffer(phys->cvars[i].name, value, sizeof(value));
        if (!strcmp(value, phys->cvars[i].value)) {
            continue;
        }
        if (OLY_WeaponRule(phys->cvars[i].name) && atof(value) != atof(phys->cvars[i].value)) {
            weaponsChanged = qtrue;  // the factory's plasma or grenade is not the preset's
        }
        Q_strncpyz(olyp.savedName[olyp.numSaved], phys->cvars[i].name, sizeof(olyp.savedName[0]));
        Q_strncpyz(olyp.savedValue[olyp.numSaved], value, sizeof(olyp.savedValue[0]));
        olyp.numSaved++;
        trap_Cvar_Set(phys->cvars[i].name, phys->cvars[i].value);
    }
    olyp.phys = phys;
    OLYP_RulesHash(rules, size, 0, 0);  // the map's: no round rules
    // marks saved from O-26 to O-35: the preset's movement and rocket (the
    // same cvars as now) and the factory's plasma gun and grenade launcher
    OLYP_Hash(OLY_RULES_O26, value, sizeof(value));
    Com_sprintf(o26Rules, sizeof(o26Rules), "%s-%s", phys->name, value);

    G_Printf("olympics: physics %s, %d cvars set, record keys %s\n", phys->name, olyp.numSaved, rules);
    if (legacy == phys) {
        OLYR_SetMigration(legacyHash, rules);
        G_Printf("olympics: marks from before O-26 (rules %s, %s) are filed under %s\n", legacyHash, legacy->name,
                 rules);
    } else {
        OLYR_SetMigration(NULL, NULL);
        G_Printf("olympics: marks from before O-26 (rules %s) were made with %s, not %s: left as they are\n",
                 legacyHash, legacy->name, phys->name);
    }
    // O-35: those marks get the new rules. Where the factory's plasma gun or
    // grenade launcher was not the preset's, the events played with them keep
    // their old keys (other rules, apart from the new marks).
    OLYR_AddMigration(o26Rules, rules, "O-35", weaponsChanged ? OLYP_PlasmaOrGrenadeKey : NULL);
    G_Printf("olympics: marks from before O-35 (rules %s) are filed under %s%s\n", o26Rules, rules,
             weaponsChanged ? ", but not plasma and grenade events: the factory's plasma gun or grenade launcher "
                              "is not the preset's"
                            : "");
}

// O-44b: a round's slide floor (olyEvent_t.slickAccel, set by the round
// settings), or with accel 0 the preset's again. The pmove cvars' handlers
// pass them to bg_pmove and to the clients (CS_PMOVEINFO) on the next frame.
void OLYP_RoundSlick(float accel, int upToSpeed) {
    trap_Cvar_Set("pmove_SlickAccel", accel > 0 ? va("%g", accel) : "0");
    trap_Cvar_Set("pmove_SlickAccelSpeed", accel > 0 && upToSpeed > 0 ? va("%d", upToSpeed) : "0");
}

// Map end: the cvars the preset changed get their values back.
void OLYP_Restore(void) {
    int i;

    for (i = olyp.numSaved - 1; i >= 0; i--) {
        trap_Cvar_Set(olyp.savedName[i], olyp.savedValue[i]);
    }
    olyp.numSaved = 0;
    olyp.phys = NULL;
}
