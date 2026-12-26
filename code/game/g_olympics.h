#ifndef G_OLYMPICS_H
#define G_OLYMPICS_H

// Olympics: short, self-contained events (long jump, strafe speed, rocket high
// jump...) played in rounds on top of the Race gametype. Each round scores on
// its own; records and personal bests are kept per Steam id.

#define OLY_NO_SCORE        0x7fffffff
#define OLY_KEY_LEN         64
#define OLY_UNITS_PER_METER 32.0f

// Mark pools: verified Steam ids never mix with unverified ones.
typedef enum {
    OLY_POOL_VERIFIED,
    OLY_POOL_UNVERIFIED,
    OLY_NUM_POOLS
} olyPool_t;

// g_gametype_olympics.c
qboolean OLY_Enabled(void);
void OLY_RegisterCvars(void);
void OLY_Init(void);
void OLY_Shutdown(void);
void OLY_RunFrame(void);
void OLY_ClientBegin(gentity_t *ent);
void OLY_ClientSpawn(gentity_t *ent);
void OLY_ClientDisconnect(gentity_t *ent);
void OLY_ClientPostThink(gentity_t *ent);
void OLY_WeaponFired(gentity_t *ent);
void OLY_ClientPushed(gentity_t *targ, gentity_t *inflictor, gentity_t *attacker);
qboolean OLY_ClientCommand(gentity_t *ent, const char *cmd);
qboolean OLY_ConsoleCommand(const char *cmd);
qboolean OLY_AbsorbSelfDamage(gentity_t *targ, gentity_t *attacker);
int OLY_CompareScores(int a, int b);
qboolean OLY_EventHigherIsBetter(const char *eventName);
const char *OLY_FormatScore(const char *eventName, int score);

// g_olympics_records.c
typedef struct {
    uint64_t steamId;
    char name[MAX_NETNAME];
    int score;
    char date[24];  // "YYYY-MM-DD HH:MM:SS", local server time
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

void OLYR_Init(void);
int OLYR_Submit(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int score);
void OLYR_RoundResult(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int attempts,
                      olyMedal_t medal);
qboolean OLYR_PersonalBest(olyPool_t pool, uint64_t steamId, const char *key, int *score);
int OLYR_Board(olyPool_t pool, const char *key, const olyRecord_t **records);
void OLYR_PrintPersonalBests(gentity_t *ent, olyPool_t pool, uint64_t steamId, const char *eventFilter);
void OLYR_Medals(olyPool_t pool, uint64_t steamId, int *gold, int *silver, int *bronze);

#endif
