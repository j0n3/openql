#ifndef G_OLYMPICS_H
#define G_OLYMPICS_H

// Olympics: short, self-contained events (long jump, strafe speed, rocket high
// jump...) played in rounds on top of the Race gametype. Each round scores on
// its own; records and personal bests are kept per Steam id.

#define OLY_NO_SCORE        0x7fffffff
#define OLY_KEY_LEN         128  // room for a 64 character map name
#define OLY_UNITS_PER_METER 32.0f

#include "g_olympics_marks.h"  // gates and targets (olyGate_t, olyTargetDef_t)

// Mark pools: verified Steam ids never mix with unverified ones. Players with
// no Steam id at all are keyed by their cl_guid in a pool (and a directory)
// of their own, so their ids can never meet a Steam id.
typedef enum {
    OLY_POOL_VERIFIED,
    OLY_POOL_UNVERIFIED,
    OLY_POOL_GUID,
    OLY_NUM_POOLS
} olyPool_t;

// g_gametype_olympics.c
qboolean OLY_Enabled(void);
void OLY_RegisterCvars(void);
void OLY_Init(void);
void OLY_Shutdown(void);
void OLY_RunFrame(void);
qboolean OLY_JoinsToWatch(gentity_t *ent);
void OLY_ClientBegin(gentity_t *ent);
void OLY_ClientSpawn(gentity_t *ent);
void OLY_ClientDisconnect(gentity_t *ent);
void OLY_ClientPostThink(gentity_t *ent);
void OLY_PreMove(gentity_t *ent, pmove_t *pm, int rawServerTime);  // O-53: around the player's move (run logs)
void OLY_PostMove(gentity_t *ent);
void OLY_WeaponFired(gentity_t *ent);
void OLY_ClientPushed(gentity_t *targ, gentity_t *inflictor, gentity_t *attacker);
qboolean OLY_ClientCommand(gentity_t *ent, const char *cmd);
qboolean OLY_ConsoleCommand(const char *cmd);
qboolean OLY_ChatCommand(gentity_t *ent, const char *text);  // O-50: "!h", "!vote ..." in say; qtrue: swallowed
void OLY_SendBoard(gentity_t *ent);  // O-40: the Olympics scoreboard, with the answer to "score"
qboolean OLY_AbsorbSelfDamage(gentity_t *targ, gentity_t *attacker);
qboolean OLY_AllowPlayerHit(gentity_t *targ, gentity_t *attacker);
qboolean OLY_PlayersCanHit(void);
qboolean OLY_HoldPlayer(gentity_t *ent);
qboolean OLY_BlockKill(gentity_t *ent);
int OLY_CompareScores(int a, int b);
qboolean OLY_EventHigherIsBetter(const char *eventName);
const char *OLY_FormatScore(const char *eventName, int score);
void OLY_SpawnPoint(gentity_t *ent, vec3_t origin, vec3_t angles);
qboolean OLY_RaceCourseActive(void);
void OLY_RaceStarted(gentity_t *ent);
int OLY_RaceFinished(gentity_t *ent);
qboolean OLY_BotCommand(int clientNum, usercmd_t *ucmd);
qboolean OLY_ArmorTicksDown(gentity_t *ent);  // armour over max health ticks down, not the loadout's in an attempt (O-37)
qboolean OLY_ForceFallDamage(gentity_t *ent);  // falls hurt in this event, whatever g_dmflags says (O-28)
void OLY_MissileExploded(gentity_t *missile, const vec3_t origin);  // targets hit by splash (O-28)
qboolean OLY_MissileFuse(gentity_t *missile, const vec3_t from, const vec3_t to, vec3_t at);  // goes off on a target (O-34)
// O-39, the solo view (g_oly_generic.c): what a player's shot makes reaches only them and whoever follows them
void OLY_ShotBegin(int clientNum);  // FireWeapon, G_RunMissile: what is made until OLY_ShotEnd is clientNum's
void OLY_ShotEnd(void);
void OLY_EntitySpawned(gentity_t *e);  // G_InitGentity
void OLY_PlayerEvent(gentity_t *e, int clientNum, qboolean event);  // a player's event for the others (event), or the spawn flash

// g_olympics_stations.c
// A station: where an event takes place on this map. Two points, each a
// position and the direction of travel there (yaw).
typedef struct {
    qboolean set;
    vec3_t origin;
    float yaw;
} olyPoint_t;

// A series of platforms (one colour): where a player starts it and the
// platforms in the order they are jumped. Comes with the map's station file.
#define OLYS_MAX_SERIES 12
#define OLYS_MAX_PLATS  16

typedef struct {
    char name[16];  // shown to players ("yellow"); may be empty
    olyPoint_t start;
    int numPlats;
    vec3_t mins[OLYS_MAX_PLATS];
    vec3_t maxs[OLYS_MAX_PLATS];
} olySeries_t;

// O-28: what a station can list for the new events, all optional: gates to
// pass in order between start and mark, targets to shoot, and spawn points
// (players appear there during its event's rounds; without them, at the start).
#define OLYS_MAX_GATES   64  // O-58: the BFG tube has 42
#define OLYS_MAX_TARGETS 24
#define OLYS_MAX_SPAWNS  16
#define OLYS_MAX_PATH    128  // O-57

typedef struct {
    char event[32];
    olyPoint_t start;
    olyPoint_t mark;  // long jump foul line, strafe gate, time trial finish
    float width;      // half width of the lines
    float back;       // how far the start area reaches behind the start (0: the default, O-24)
    int numSeries;
    olySeries_t series[OLYS_MAX_SERIES];
    int numGates;
    olyGate_t gates[OLYS_MAX_GATES];
    int numTargets;
    olyTargetDef_t targets[OLYS_MAX_TARGETS];
    int numSpawns;
    olyPoint_t spawns[OLYS_MAX_SPAWNS];
    int numPath;                  // O-57: a line along the course for bot pilots (standing points), not in the id
    float path[OLYS_MAX_PATH][3];
} olyStation_t;

void OLYS_Load(void);
qboolean OLYS_Save(void);
olyStation_t *OLYS_Edit(const char *event, qboolean create);
const olyStation_t *OLYS_Get(const char *event);  // any station with a start; callers check the rest
qboolean OLYS_Remove(const char *event);
int OLYS_Count(void);
const olyStation_t *OLYS_At(int index);
qboolean OLYS_Dirty(void);
void OLYS_Hash(const olyStation_t *st, char *out, int size);

// g_olympics_physics.c (O-26)
extern vmCvar_t oly_physics;
void OLYP_RegisterCvars(void);
void OLYP_Apply(char *rules, int size);
void OLYP_Restore(void);
void OLYP_RulesHash(char *out, int size, float slickAccel, int slickAccelSpeed);
void OLYP_LiveRulesHash(char *out, int size);
void OLYP_RoundSlick(float accel, int upToSpeed);
const char *OLYP_Title(void);
const char *OLYP_Name(void);

// g_olympics_records.c
typedef struct {
    uint64_t steamId;
    char name[MAX_NETNAME];
    int score;
    char date[24];  // "YYYY-MM-DD HH:MM:SS", local server time
    int flags;      // O-53: OLYF_* (g_olympics_fair.h): who made it, and why it is under review
} olyRecord_t;

#define OLYR_TOP 10

#define OLYR_NEW_PB     1
#define OLYR_NEW_RECORD 2

typedef enum {
    OLY_MEDAL_NONE,
    OLY_MEDAL_GOLD,
    OLY_MEDAL_SILVER,
    OLY_MEDAL_BRONZE
} olyMedal_t;

// Marks saved before O-26 have keys ending in "-<fromHash>": at the next
// OLYR_Init they get "-<toRules>" in their files ("cpm-<hash>"). NULLs: none.
// It clears the migrations added before.
void OLYR_SetMigration(const char *fromHash, const char *toRules);
// O-35: one more migration, keys ending in "-<fromRules>" ("cpm-<old hash>")
// get "-<toRules>", but not those skip says (NULL: all). label names the rules
// change in the log ("marks from before O-35").
void OLYR_AddMigration(const char *fromRules, const char *toRules, const char *label,
                       qboolean (*skip)(const char *key));
void OLYR_Init(void);
int OLYR_Submit(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int score);
// O-53: marks with flags, and their review (oly_review)
int OLYR_SubmitFlagged(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int score, int markFlags,
                       int *boardPos);
qboolean OLYR_AddFlags(olyPool_t pool, uint64_t id, const char *key, int score, int flags);
qboolean OLYR_ReviewOk(olyPool_t pool, const char *key, int rank, olyRecord_t *out);
qboolean OLYR_Reject(olyPool_t pool, const char *key, int rank, olyRecord_t *out);
int OLYR_ListRejected(olyPool_t pool, const char *key,
                      void (*each)(int n, const char *key, const olyRecord_t *rec, void *ctx), void *ctx);
int OLYR_Restore(olyPool_t pool, const char *key, int n, olyRecord_t *out);
void OLYR_RoundResult(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int attempts,
                      olyMedal_t medal);
qboolean OLYR_PersonalBest(olyPool_t pool, uint64_t steamId, const char *key, int *score);
int OLYR_Board(olyPool_t pool, const char *key, const olyRecord_t **records);
void OLYR_PrintPersonalBests(gentity_t *ent, olyPool_t pool, uint64_t steamId, const char *eventFilter);
void OLYR_Medals(olyPool_t pool, uint64_t steamId, int *gold, int *silver, int *bronze);

// O-50: the server's medal table (the players with the most medals, from the
// player files) and a player's totals, for the chat commands
#define OLYR_MEDAL_TOP 10

typedef struct {
    uint64_t steamId;
    char name[MAX_NETNAME];
    int gold, silver, bronze;
} olyMedalRow_t;

typedef struct {
    int gold, silver, bronze;
    int marks;     // personal bests saved, every key (any map, any rules)
    int attempts;  // attempts counted in them
} olyStats_t;

int OLYR_MedalTable(olyPool_t pool, const olyMedalRow_t **rows);
qboolean OLYR_Stats(olyPool_t pool, uint64_t steamId, olyStats_t *stats);

#endif
