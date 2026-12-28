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

#include "g_local.h"
#include "g_olympics.h"
#include "g_olympics_physics.h"

vmCvar_t oly_physics;

// Physics that change what a mark is worth. Their values form the hash in
// every record key, so marks made under other physics never mix. The first
// OLYP_LEGACY_RULES are the list from before O-26: marks saved then have the
// hash of those alone.
static const char *olyRuleCvars[] = {
    "g_speed", "g_gravity", "sv_fps", "g_knockback", "g_knockback_rl_self", "g_knockback_z_self",
    "g_max_knockback", "g_velocity_rl", "g_splashradius_rl", "weapon_reload_rl", "g_gauntletSpeedFactor",
    "pmove_AirAccel", "pmove_AirControl", "pmove_AirStepFriction", "pmove_AirSteps", "pmove_AirStopAccel",
    "pmove_AutoHop", "pmove_BunnyHop", "pmove_ChainJump", "pmove_ChainJumpVelocity",
    "pmove_CircleStrafeFriction", "pmove_CrouchSlide", "pmove_CrouchSlideFriction", "pmove_CrouchSlideTime",
    "pmove_CrouchStepJump", "pmove_DoubleJump", "pmove_JumpTimeDeltaMin", "pmove_JumpVelocity",
    "pmove_JumpVelocityMax", "pmove_JumpVelocityScaleAdd", "pmove_JumpVelocityTimeThreshold",
    "pmove_JumpVelocityTimeThresholdOffset", "pmove_RampJump", "pmove_RampJumpScale", "pmove_StepHeight",
    "pmove_StepJump", "pmove_StepJumpVelocity", "pmove_StrafeAccel", "pmove_WalkAccel", "pmove_WalkFriction",
    "pmove_WaterSwimScale", "pmove_WaterWadeScale", "pmove_WishSpeed", "pmove_noPlayerClip",
    // event parameters
    "oly_runUp", "oly_strafeTime",
    // O-26: the rocket's splash pushes a rocket jump (VQ3 100, Quake Live 84)
    "g_splashdamage_rl",
};

#define OLYP_LEGACY_RULES 46  // olyRuleCvars up to oly_strafeTime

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

// FNV-1a over "name=value;" of the first count rule cvars.
static void OLYP_Hash(int count, char *out, int size) {
    char value[MAX_CVAR_VALUE_STRING];
    unsigned int h = 2166136261u;
    const char *p;
    int i;

    for (i = 0; i < count; i++) {
        trap_Cvar_VariableStringBuffer(olyRuleCvars[i], value, sizeof(value));
        for (p = olyRuleCvars[i]; *p; p++) {
            h = (h ^ (unsigned char)*p) * 16777619u;
        }
        h = (h ^ '=') * 16777619u;
        for (p = value; *p; p++) {
            h = (h ^ (unsigned char)*p) * 16777619u;
        }
        h = (h ^ ';') * 16777619u;
    }
    Com_sprintf(out, size, "%08x", h);
}

// The rules part of record keys right now: "<physics>-<hash>".
void OLYP_RulesHash(char *out, int size) {
    char hash[16];

    OLYP_Hash((int)ARRAY_LEN(olyRuleCvars), hash, sizeof(hash));
    Com_sprintf(out, size, "%s-%s", olyp.phys ? olyp.phys->name : OLY_PHYSICS_DEFAULT, hash);
}

const char *OLYP_Title(void) {
    return olyp.phys ? olyp.phys->title : "";
}

// Map start: sets the preset of oly_physics and gives the rules part of this
// map's record keys.
void OLYP_Apply(char *rules, int size) {
    const olyPhysics_t *phys = OLY_FindPhysics(oly_physics.string);
    const olyPhysics_t *legacy;
    char legacyHash[16], value[MAX_CVAR_VALUE_STRING];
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
    OLYP_Hash(OLYP_LEGACY_RULES, legacyHash, sizeof(legacyHash));
    trap_Cvar_VariableStringBuffer("pmove_AirControl", value, sizeof(value));
    legacy = OLY_LegacyPhysics(value);

    for (i = 0; i < phys->numCvars && olyp.numSaved < OLYP_MAX_SAVED; i++) {
        trap_Cvar_VariableStringBuffer(phys->cvars[i].name, value, sizeof(value));
        if (!strcmp(value, phys->cvars[i].value)) {
            continue;
        }
        Q_strncpyz(olyp.savedName[olyp.numSaved], phys->cvars[i].name, sizeof(olyp.savedName[0]));
        Q_strncpyz(olyp.savedValue[olyp.numSaved], value, sizeof(olyp.savedValue[0]));
        olyp.numSaved++;
        trap_Cvar_Set(phys->cvars[i].name, phys->cvars[i].value);
    }
    olyp.phys = phys;
    OLYP_RulesHash(rules, size);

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
