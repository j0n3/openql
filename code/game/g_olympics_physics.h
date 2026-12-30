#ifndef G_OLYMPICS_PHYSICS_H
#define G_OLYMPICS_PHYSICS_H

// Olympics physics (O-26): the server runs every event with VQ3 or CPM
// movement, set by oly_physics at map start. A preset is the value of every
// movement cvar (and the rocket's push) the presets touch; the game sets them
// all, so the physics never depends on the factory or on the map before.
// Pure data and rules, shared by the game (g_olympics_physics.c), the records
// regression test and the jump simulator (misc/olympics/stadium/jumpsim.c).
// Needs q_shared.h.
//
// What this pmove can do (bg_pmove.c): a player moves with Quake Live's PQL
// rules when PMF_PROMODE is set (at spawn, when pmove_AirControl is not 0) and
// with VQL rules otherwise. PM_SetMovementConfig sets these from that flag on
// every move, so their cvars do nothing:
//   PQL: air control 150, air accel 1.1, air stop accel 2.5, strafe accel 70,
//        wish speed 35, walk accel 15, circle strafe friction 5.5, chain jump 3
//   VQL: no air control, air accel 1, walk accel 10, wish speed 400, chain jump 1
// The rest comes from the cvars, so a preset picks the mode with AirControl and
// tunes jumps, steps and the rocket with the others.

typedef struct {
    const char *name;
    const char *value;
} olyPhysCvar_t;

// VQ3: Quake 3's own movement. VQL with its additions turned off: no chain
// jump bonus (JumpVelocityScaleAdd 0 under chain jump 1), no ramp jump, no step
// or crouch step jump, no air steps (VQ3's step check), step 18, jump 270, no
// holding jump to hop, no forward bunny hop speed. Rocket as in Quake 3: speed
// 900, splash 100, knockback 1 (also on yourself), push capped at 200, the
// splash's 24 up. Plasma gun and grenade launcher as in Quake 3 too (O-35).
static const olyPhysCvar_t olyPhysVQ3[] = {
    {"pmove_AirControl", "0"},
    {"pmove_AirAccel", "1.0f"},
    {"pmove_AirStopAccel", "1.0f"},
    {"pmove_StrafeAccel", "1.0f"},
    {"pmove_WishSpeed", "400.0f"},
    {"pmove_WalkAccel", "10.0f"},
    {"pmove_WalkFriction", "6.0f"},
    {"pmove_CircleStrafeFriction", "6.0f"},
    {"pmove_JumpVelocity", "270"},
    {"pmove_JumpVelocityMax", "700.0f"},
    {"pmove_ChainJump", "0"},
    {"pmove_ChainJumpVelocity", "0"},
    {"pmove_StepJumpVelocity", "0"},
    {"pmove_JumpVelocityScaleAdd", "0"},
    {"pmove_JumpVelocityTimeThreshold", "500.0f"},
    {"pmove_JumpVelocityTimeThresholdOffset", "0.6f"},
    {"pmove_JumpTimeDeltaMin", "0"},
    {"pmove_RampJump", "0"},
    {"pmove_RampJumpScale", "1.0f"},
    {"pmove_StepJump", "0"},
    {"pmove_CrouchStepJump", "0"},
    {"pmove_AirSteps", "0"},
    {"pmove_AirStepFriction", "0.03f"},
    {"pmove_StepHeight", "18"},
    {"pmove_AutoHop", "0"},
    {"pmove_BunnyHop", "0"},
    {"pmove_DoubleJump", "0"},
    {"pmove_CrouchSlide", "0"},
    {"pmove_SlickAccel", "0"},
    {"pmove_SlickAccelSpeed", "0"},
    {"pmove_WaterSwimScale", "0.5"},
    {"pmove_WaterWadeScale", "0.7"},
    // O-53: fixed 8 ms movement steps, the same for every client's frame rate
    {"pmove_fixed", "1"},
    {"pmove_msec", "8"},
    {"g_knockback", "1000"},
    {"g_knockback_rl", "1"},
    {"g_knockback_rl_self", "1"},
    {"g_knockback_z", "24"},
    {"g_knockback_z_self", "24"},
    {"g_max_knockback", "200"},
    {"g_velocity_rl", "900"},
    {"g_splashdamage_rl", "100"},
    {"g_splashradius_rl", "120"},
    // O-35: plasma gun and grenade launcher as in Quake 3 (knockback 1, the
    // plasma's splash 15 within 20, the grenade thrown at 700)
    {"g_knockback_pg", "1"},
    {"g_knockback_pg_self", "1"},
    {"g_splashdamage_pg", "15"},
    {"g_splashradius_pg", "20"},
    {"g_velocity_pg", "2000"},
    {"weapon_reload_pg", "100"},
    {"g_knockback_gl", "1"},
    {"g_splashdamage_gl", "100"},
    {"g_splashradius_gl", "150"},
    {"g_velocity_gl", "700"},
    {"weapon_reload_gl", "800"},
};

// CPM: Challenge ProMode's movement as far as PQL gets. PQL's air control,
// stop and strafe accel and walk accel; CPM's double jump (+100 up within
// 400 ms of the last jump, also on stairs: chain jump 3 with a 400 ms window),
// additive ramp jumps, air steps and step jumps, step 18, jump 270, holding
// jump hops, no forward bunny hop speed. The rocket, the plasma gun and the
// grenade launcher stay as in Quake Live's race factory (PQL): CPM's own
// weapons are not modelled.
static const olyPhysCvar_t olyPhysCPM[] = {
    {"pmove_AirControl", "1"},
    {"pmove_AirAccel", "1.0f"},
    {"pmove_AirStopAccel", "1.0f"},
    {"pmove_StrafeAccel", "1.0f"},
    {"pmove_WishSpeed", "400.0f"},
    {"pmove_WalkAccel", "10.0f"},
    {"pmove_WalkFriction", "6.0f"},
    {"pmove_CircleStrafeFriction", "6.0f"},
    {"pmove_JumpVelocity", "270"},
    {"pmove_JumpVelocityMax", "700.0f"},
    {"pmove_ChainJump", "3"},
    {"pmove_ChainJumpVelocity", "100"},
    {"pmove_StepJumpVelocity", "100"},
    {"pmove_JumpVelocityScaleAdd", "0.4f"},
    {"pmove_JumpVelocityTimeThreshold", "400"},
    {"pmove_JumpVelocityTimeThresholdOffset", "1"},
    {"pmove_JumpTimeDeltaMin", "50"},
    {"pmove_RampJump", "1"},
    {"pmove_RampJumpScale", "1.0f"},
    {"pmove_StepJump", "1"},
    {"pmove_CrouchStepJump", "0"},
    {"pmove_AirSteps", "1"},
    {"pmove_AirStepFriction", "0.03f"},
    {"pmove_StepHeight", "18"},
    {"pmove_AutoHop", "1"},
    {"pmove_BunnyHop", "0"},
    {"pmove_DoubleJump", "0"},
    {"pmove_CrouchSlide", "0"},
    {"pmove_SlickAccel", "0"},
    {"pmove_SlickAccelSpeed", "0"},
    {"pmove_WaterSwimScale", "0.5"},
    {"pmove_WaterWadeScale", "0.7"},
    // O-53: fixed 8 ms movement steps, the same for every client's frame rate
    {"pmove_fixed", "1"},
    {"pmove_msec", "8"},
    {"g_knockback", "1000"},
    {"g_knockback_rl", "1.10"},
    {"g_knockback_rl_self", "1.10"},
    {"g_knockback_z", "40"},
    {"g_knockback_z_self", "24"},
    {"g_max_knockback", "160"},
    {"g_velocity_rl", "1000"},
    {"g_splashdamage_rl", "84"},
    {"g_splashradius_rl", "120"},
    // O-35: plasma gun and grenade launcher as in Quake Live's race factory
    // (PQL): the plasma pushes others 1.25 and yourself 1.3 within 32, the
    // grenade is thrown at 800 and pushes 1.1
    {"g_knockback_pg", "1.25"},
    {"g_knockback_pg_self", "1.30"},
    {"g_splashdamage_pg", "15"},
    {"g_splashradius_pg", "32"},
    {"g_velocity_pg", "2000"},
    {"weapon_reload_pg", "100"},
    {"g_knockback_gl", "1.10"},
    {"g_splashdamage_gl", "100"},
    {"g_splashradius_gl", "150"},
    {"g_velocity_gl", "800"},
    {"weapon_reload_gl", "800"},
};

// Physics that change what a mark is worth. Their values form the hash in
// every record key, so marks made under other physics never mix. The first
// OLY_RULES_O26 are the list from before O-35 (marks saved then have the hash
// of those), the first OLY_RULES_LEGACY the list from before O-26.
static const char *const olyRuleCvars[] = {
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
    // O-35: the plasma gun and the grenade launcher (plasma climbs, grenade jumps)
    "g_knockback_pg", "g_knockback_pg_self", "g_splashdamage_pg", "g_splashradius_pg", "g_velocity_pg",
    "weapon_reload_pg", "g_knockback_gl", "g_splashdamage_gl", "g_splashradius_gl", "g_velocity_gl",
    "weapon_reload_gl",
    // O-53: fixed-step movement (every key changed with it: older marks are
    // not comparable, and are not migrated)
    "pmove_fixed", "pmove_msec",
};

#define OLY_NUM_RULES ((int)(sizeof(olyRuleCvars) / sizeof(olyRuleCvars[0])))

// O-44b: rule cvars a round may set (OLY_RoundSettings: the slide lap's slide
// floor) and the presets pin to 0 for every other round. An event's key has
// the values its round sets (OLYP_RulesHash), only when not 0, so every key
// made without them stays as it was; a server whose values are not the
// round's saves no marks.
static const char *const olyRoundRuleCvars[] = {
    "pmove_SlickAccel", "pmove_SlickAccelSpeed",
};

#define OLY_NUM_ROUND_RULES ((int)(sizeof(olyRoundRuleCvars) / sizeof(olyRoundRuleCvars[0])))
#define OLY_RULES_LEGACY 46  // olyRuleCvars up to oly_strafeTime: before O-26
#define OLY_RULES_O26 47     // up to g_splashdamage_rl: O-26 to O-35
#define OLY_RULES_O35 58     // up to weapon_reload_gl: O-35 to O-53

// Whether a rule cvar is one O-35 added (plasma gun and grenade launcher).
static ID_INLINE qboolean OLY_WeaponRule(const char *cvar) {
    int i;

    for (i = OLY_RULES_O26; cvar && i < OLY_RULES_O35; i++) {
        if (!Q_stricmp(cvar, olyRuleCvars[i])) {
            return qtrue;
        }
    }
    return qfalse;
}

typedef struct {
    const char *name;   // oly_physics value, and the tag in record keys
    const char *title;  // as players see it
    const olyPhysCvar_t *cvars;
    int numCvars;
} olyPhysics_t;

static const olyPhysics_t olyPhysicsList[] = {
    {"vq3", "VQ3", olyPhysVQ3, (int)(sizeof(olyPhysVQ3) / sizeof(olyPhysVQ3[0]))},
    {"cpm", "CPM", olyPhysCPM, (int)(sizeof(olyPhysCPM) / sizeof(olyPhysCPM[0]))},
};

#define OLY_NUM_PHYSICS ((int)(sizeof(olyPhysicsList) / sizeof(olyPhysicsList[0])))

// The default: the records saved before O-26 were made with Quake Live's race
// factory, which is PQL (pmove_AirControl 1), the CPM-like physics.
#define OLY_PHYSICS_DEFAULT "cpm"

// A preset by its oly_physics value (any case), or NULL.
static ID_INLINE const olyPhysics_t *OLY_FindPhysics(const char *name) {
    int i;

    for (i = 0; name && i < OLY_NUM_PHYSICS; i++) {
        if (!Q_stricmp(name, olyPhysicsList[i].name)) {
            return &olyPhysicsList[i];
        }
    }
    return NULL;
}

// The preset's value for a cvar, or NULL when the preset leaves it alone.
static ID_INLINE const char *OLY_PhysicsValue(const olyPhysics_t *phys, const char *cvar) {
    int i;

    for (i = 0; phys && i < phys->numCvars; i++) {
        if (!Q_stricmp(phys->cvars[i].name, cvar)) {
            return phys->cvars[i].value;
        }
    }
    return NULL;
}

// Which physics marks saved before O-26 were made with: the factory's
// pmove_AirControl before the preset (PQL is CPM-like, VQL is VQ3-like).
static ID_INLINE const olyPhysics_t *OLY_LegacyPhysics(const char *airControl) {
    return OLY_FindPhysics(airControl && atof(airControl) != 0 ? "cpm" : "vq3");
}

// Record keys end in "#r<version>-<rules>", and rules is "<physics>-<hash>"
// since O-26 ("longjump@*#r3-cpm-1a2b3c4d"). Before, it was the hash alone.
// A key made before O-26 under the rules hash fromHash gets the rules toRules:
// true when key is such a key (and out gets the new key).
static ID_INLINE qboolean OLY_MigrateKey(const char *key, const char *fromHash, const char *toRules, char *out,
                                         int size) {
    const char *p;
    int keyLen, hashLen, digits = 0;

    if (!key || !fromHash || !fromHash[0] || !toRules || !toRules[0]) {
        return qfalse;
    }
    keyLen = (int)strlen(key);
    hashLen = (int)strlen(fromHash);
    if (keyLen < hashLen + 4 || strcmp(key + keyLen - hashLen, fromHash) || key[keyLen - hashLen - 1] != '-') {
        return qfalse;
    }
    // "#r" and the version's digits right before the "-"
    for (p = key + keyLen - hashLen - 2; p > key && *p >= '0' && *p <= '9'; p--) {
        digits++;
    }
    if (!digits || p - key < 1 || p[0] != 'r' || p[-1] != '#') {
        return qfalse;
    }
    if (keyLen - hashLen + (int)strlen(toRules) + 1 > size) {
        return qfalse;
    }
    Q_strncpyz(out, key, keyLen - hashLen + 1);
    Q_strcat(out, size, toRules);
    return qtrue;
}

#endif
