// Olympics records: personal bests per Steam id, one JSON file per player,
// and the server top 10 per mark key, rebuilt from those files at map start.
//
// File: olympics/players/<steamid>.json (verified Steam ids)
//       olympics/unverified/players/<steamid>.json (oly_requireSteamAuth 0)
//       olympics/unverified/guid/<16 hex digits>.json (no Steam id: cl_guid)
// Key:  <event>@<map or *>#r<rules version>-<physics>-<rules hash>
//       ("longjump@*#r3-cpm-1a2b3c4d"; before O-26 there was no <physics>:
//       OLYR_SetMigration files those keys under the physics they were made with)

#include "g_local.h"
#include "g_json.h"
#include "g_olympics.h"
#include "g_olympics_json.h"
#include "g_olympics_physics.h"

#define OLYR_MAX_PB       128
#define OLYR_MAX_BOARDS   128
#define OLYR_FILE_MAX     65536
#define OLYR_LIST_MAX     131072

typedef struct {
    char key[OLY_KEY_LEN];
    int score;
    char date[24];
    int attempts;
} olyPB_t;

typedef struct {
    uint64_t steamId;
    char lastName[MAX_NETNAME];
    int numPB;
    olyPB_t pb[OLYR_MAX_PB];
    int gold, silver, bronze;
} olyPlayerFile_t;

typedef struct {
    char key[OLY_KEY_LEN];
    int count;
    olyRecord_t rec[OLYR_TOP];
} olyBoard_t;

static olyBoard_t olyBoards[OLY_NUM_POOLS][OLYR_MAX_BOARDS];
static int olyNumBoards[OLY_NUM_POOLS];
static qboolean olyBoardsFullWarned;

static olyPlayerFile_t olyFile;

// O-50: the server's medal table, per pool, the players with the most medals
// (gold, then silver, then bronze). Rebuilt from the files at map start, and
// kept up to date by OLYR_RoundResult: medals only ever go up, so a player
// out of the table gets in when their new count beats the last row.
static olyMedalRow_t olyMedalTable[OLY_NUM_POOLS][OLYR_MEDAL_TOP];
static int olyNumMedalRows[OLY_NUM_POOLS];

// Keys ending in "-<from>" become "-<to>": marks from before O-26 (from is the
// hash alone) and, since O-35, from before the plasma and grenade cvars joined
// the rules (from is "<physics>-<hash>"). skip: keys that stay as they are.
#define OLYR_MAX_MIGRATIONS 2

static struct {
    char from[32];
    char to[32];
    char label[16];  // "O-26": the log says "marks from before O-26"
    qboolean (*skip)(const char *key);
    int moved, files;
} olyMigrations[OLYR_MAX_MIGRATIONS];
static int olyNumMigrations;
static char olyFileBuf[OLYR_FILE_MAX + 1];

static const char *OLYR_Dir(olyPool_t pool) {
    switch (pool) {
    case OLY_POOL_VERIFIED: return "olympics/players";
    case OLY_POOL_GUID: return "olympics/unverified/guid";
    default: return "olympics/unverified/players";
    }
}

// A player's file name: Steam ids in decimal, guid ids as 16 hex digits.
static const char *OLYR_FileName(olyPool_t pool, uint64_t id) {
    return pool == OLY_POOL_GUID ? va("%016llx", (unsigned long long)id) : va("%llu", (unsigned long long)id);
}

static uint64_t OLYR_IdFromFileName(olyPool_t pool, const char *name) {
    return (uint64_t)strtoull(name, NULL, pool == OLY_POOL_GUID ? 16 : 10);
}

static const char *OLYR_Path(olyPool_t pool, uint64_t steamId) {
    return va("%s/%s.json", OLYR_Dir(pool), OLYR_FileName(pool, steamId));
}

// A copy written before every save: if the server dies while the main file
// is half written, the copy still holds the same, complete content.
static const char *OLYR_BackupPath(olyPool_t pool, uint64_t steamId) {
    return va("%s/%s.bak", OLYR_Dir(pool), OLYR_FileName(pool, steamId));
}

typedef enum {
    OLYR_FILE_BAD = -1,     // exists but cannot be read: never overwrite it
    OLYR_FILE_MISSING = 0,
    OLYR_FILE_OK = 1
} olyFileStatus_t;

static void OLYR_Now(char *out, int size) {
    qtime_t t;

    trap_RealTime(&t);
    Com_sprintf(out, size, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                t.tm_hour, t.tm_min, t.tm_sec);
}

// a beats b under the direction of the key's event
static qboolean OLYR_Better(const char *key, int a, int b) {
    char eventName[OLY_KEY_LEN];
    int i;

    if (b == OLY_NO_SCORE) {
        return a != OLY_NO_SCORE;
    }
    if (a == OLY_NO_SCORE) {
        return qfalse;
    }
    for (i = 0; key[i] && key[i] != '@' && i < (int)sizeof(eventName) - 1; i++) {
        eventName[i] = key[i];
    }
    eventName[i] = '\0';
    return OLY_EventHigherIsBetter(eventName) ? (a > b) : (a < b);
}

/*
==============================================================================
Player files
==============================================================================
*/

static void OLYR_ClearFile(olyPlayerFile_t *pf, uint64_t steamId) {
    Com_Memset(pf, 0, sizeof(*pf));
    pf->steamId = steamId;
}

// Reads a player file by path; pf is left empty unless it returns OLYR_FILE_OK.
static olyFileStatus_t OLYR_LoadPath(const char *path, uint64_t steamId, olyPlayerFile_t *pf) {
    fileHandle_t f;
    int len, root, pbs, medals, c;

    OLYR_ClearFile(pf, steamId);
    len = trap_FS_FOpenFile(path, &f, FS_READ);
    if (!f) {
        return OLYR_FILE_MISSING;
    }
    if (len <= 0 || len > OLYR_FILE_MAX) {
        G_Printf("olympics: %s has a bad size (%d bytes), ignored\n", path, len);
        trap_FS_FCloseFile(f);
        return OLYR_FILE_BAD;
    }
    trap_FS_Read(olyFileBuf, len, f);
    trap_FS_FCloseFile(f);
    olyFileBuf[len] = '\0';

    root = OJ_Parse(olyFileBuf);
    if (root < 0 || ojNodes[root].type != OJ_OBJECT) {
        G_Printf("olympics: could not parse %s\n", path);
        OLYR_ClearFile(pf, steamId);
        return OLYR_FILE_BAD;
    }

    if (!pf->steamId) {
        pf->steamId = (uint64_t)strtoull(OJ_Str(root, "steamId", "0"), NULL, 10);
    }
    Q_strncpyz(pf->lastName, OJ_Str(root, "lastName", ""), sizeof(pf->lastName));

    pbs = OJ_Get(root, "pb");
    if (pbs >= 0 && ojNodes[pbs].type == OJ_OBJECT) {
        for (c = ojNodes[pbs].child; c >= 0 && pf->numPB < OLYR_MAX_PB; c = ojNodes[c].next) {
            olyPB_t *pb;

            if (!ojNodes[c].key || ojNodes[c].type != OJ_OBJECT || OJ_Get(c, "score") < 0) {
                continue;
            }
            pb = &pf->pb[pf->numPB++];
            Q_strncpyz(pb->key, ojNodes[c].key, sizeof(pb->key));
            pb->score = OJ_Int(c, "score", OLY_NO_SCORE);
            Q_strncpyz(pb->date, OJ_Str(c, "date", ""), sizeof(pb->date));
            pb->attempts = OJ_Int(c, "attempts", 0);
        }
    }

    medals = OJ_Get(root, "medals");
    pf->gold = OJ_Int(medals, "gold", 0);
    pf->silver = OJ_Int(medals, "silver", 0);
    pf->bronze = OJ_Int(medals, "bronze", 0);
    return OLYR_FILE_OK;
}

static olyFileStatus_t OLYR_Load(olyPool_t pool, uint64_t steamId, olyPlayerFile_t *pf) {
    olyFileStatus_t status = OLYR_LoadPath(OLYR_Path(pool, steamId), steamId, pf);

    if (status == OLYR_FILE_BAD) {
        if (OLYR_LoadPath(OLYR_BackupPath(pool, steamId), steamId, pf) == OLYR_FILE_OK) {
            G_Printf("olympics: recovered %llu from its backup copy\n", (unsigned long long)steamId);
            return OLYR_FILE_OK;
        }
        G_Printf("olympics: player file for %llu is unreadable; it is left untouched\n",
                 (unsigned long long)steamId);
    }
    return status;
}

static void OLYR_WriteFile(const char *path, const char *text) {
    fileHandle_t f;

    trap_FS_FOpenFile(path, &f, FS_WRITE);
    if (!f) {
        G_Printf("olympics: could not write %s\n", path);
        return;
    }
    trap_FS_Write(text, (int)strlen(text), f);
    trap_FS_FCloseFile(f);
}

static void OLYR_Save(olyPool_t pool, const olyPlayerFile_t *pf) {
    static char out[OLYR_FILE_MAX];
    jnode_t *root, *pbs, *medals;
    int i;

    J_Reset();
    root = J_Object();
    if (pool == OLY_POOL_GUID) {
        J_SetString(root, "guid", OLYR_FileName(pool, pf->steamId));
    } else {
        J_SetString(root, "steamId", va("%llu", (unsigned long long)pf->steamId));
    }
    J_SetString(root, "lastName", pf->lastName);
    pbs = J_Object();
    for (i = 0; i < pf->numPB; i++) {
        jnode_t *pb = J_Object();

        J_SetInt(pb, "score", pf->pb[i].score);
        J_SetString(pb, "date", pf->pb[i].date);
        J_SetInt(pb, "attempts", pf->pb[i].attempts);
        J_SetNode(pbs, pf->pb[i].key, pb);
    }
    J_SetNode(root, "pb", pbs);
    medals = J_Object();
    J_SetInt(medals, "gold", pf->gold);
    J_SetInt(medals, "silver", pf->silver);
    J_SetInt(medals, "bronze", pf->bronze);
    J_SetNode(root, "medals", medals);

    if (!J_Write(root, out, sizeof(out))) {
        G_Printf("olympics: player file for %llu is too large to write\n", (unsigned long long)pf->steamId);
        return;
    }
    OLYR_WriteFile(OLYR_BackupPath(pool, pf->steamId), out);
    OLYR_WriteFile(OLYR_Path(pool, pf->steamId), out);
}

static olyPB_t *OLYR_FindPB(olyPlayerFile_t *pf, const char *key, qboolean create) {
    int i;

    for (i = 0; i < pf->numPB; i++) {
        if (!strcmp(pf->pb[i].key, key)) {
            return &pf->pb[i];
        }
    }
    if (!create || pf->numPB >= OLYR_MAX_PB) {
        return NULL;
    }
    Com_Memset(&pf->pb[pf->numPB], 0, sizeof(olyPB_t));
    Q_strncpyz(pf->pb[pf->numPB].key, key, sizeof(pf->pb[pf->numPB].key));
    pf->pb[pf->numPB].score = OLY_NO_SCORE;
    return &pf->pb[pf->numPB++];
}

/*
==============================================================================
Medal table (O-50)
==============================================================================
*/

// a's medals rank ahead of b's
static qboolean OLYR_MedalsAhead(int ag, int as, int ab, const olyMedalRow_t *b) {
    if (ag != b->gold) {
        return ag > b->gold;
    }
    if (as != b->silver) {
        return as > b->silver;
    }
    return ab > b->bronze;
}

static void OLYR_MedalInsert(olyPool_t pool, const olyPlayerFile_t *pf) {
    olyMedalRow_t *rows = olyMedalTable[pool];
    int *count = &olyNumMedalRows[pool];
    int i, pos;

    if (pf->gold < 0 || pf->silver < 0 || pf->bronze < 0) {
        return;  // a hand-edited file: not ranked
    }
    for (i = 0; i < *count; i++) {
        if (rows[i].steamId == pf->steamId) {
            memmove(&rows[i], &rows[i + 1], (*count - i - 1) * sizeof(olyMedalRow_t));
            (*count)--;
            break;
        }
    }
    if (!pf->steamId || pf->gold + pf->silver + pf->bronze <= 0) {
        return;
    }
    // ties keep the row already there ahead
    for (pos = 0; pos < *count; pos++) {
        if (OLYR_MedalsAhead(pf->gold, pf->silver, pf->bronze, &rows[pos])) {
            break;
        }
    }
    if (pos >= OLYR_MEDAL_TOP) {
        return;
    }
    if (*count == OLYR_MEDAL_TOP) {
        (*count)--;
    }
    memmove(&rows[pos + 1], &rows[pos], (*count - pos) * sizeof(olyMedalRow_t));
    rows[pos].steamId = pf->steamId;
    Q_strncpyz(rows[pos].name, pf->lastName, sizeof(rows[pos].name));
    rows[pos].gold = pf->gold;
    rows[pos].silver = pf->silver;
    rows[pos].bronze = pf->bronze;
    (*count)++;
}

/*
==============================================================================
Server boards (top 10 per key)
==============================================================================
*/

static olyBoard_t *OLYR_FindBoard(olyPool_t pool, const char *key, qboolean create) {
    int i;

    for (i = 0; i < olyNumBoards[pool]; i++) {
        if (!strcmp(olyBoards[pool][i].key, key)) {
            return &olyBoards[pool][i];
        }
    }
    if (!create) {
        return NULL;
    }
    if (olyNumBoards[pool] >= OLYR_MAX_BOARDS) {
        if (!olyBoardsFullWarned) {
            G_Printf("olympics: too many record keys, new keys are not ranked\n");
            olyBoardsFullWarned = qtrue;
        }
        return NULL;
    }
    i = olyNumBoards[pool]++;
    Com_Memset(&olyBoards[pool][i], 0, sizeof(olyBoard_t));
    Q_strncpyz(olyBoards[pool][i].key, key, sizeof(olyBoards[pool][i].key));
    return &olyBoards[pool][i];
}

// Returns the 0-based position the mark took on the board, or -1.
static int OLYR_BoardInsert(olyPool_t pool, const char *key, uint64_t steamId, const char *name, int score,
                            const char *date) {
    olyBoard_t *b = OLYR_FindBoard(pool, key, qtrue);
    int i, pos;

    if (!b || score == OLY_NO_SCORE) {
        return -1;
    }

    // one row per player: drop the old row only if the new mark beats it
    for (i = 0; i < b->count; i++) {
        if (b->rec[i].steamId == steamId) {
            if (!OLYR_Better(key, score, b->rec[i].score)) {
                return -1;
            }
            memmove(&b->rec[i], &b->rec[i + 1], (b->count - i - 1) * sizeof(olyRecord_t));
            b->count--;
            break;
        }
    }

    // ties keep the older mark ahead, also when rebuilt from files
    for (pos = 0; pos < b->count; pos++) {
        if (OLYR_Better(key, score, b->rec[pos].score) ||
            (score == b->rec[pos].score && Q_stricmp(date, b->rec[pos].date) < 0)) {
            break;
        }
    }
    if (pos >= OLYR_TOP) {
        return -1;
    }
    if (b->count == OLYR_TOP) {
        b->count--;
    }
    memmove(&b->rec[pos + 1], &b->rec[pos], (b->count - pos) * sizeof(olyRecord_t));
    b->rec[pos].steamId = steamId;
    Q_strncpyz(b->rec[pos].name, name, sizeof(b->rec[pos].name));
    b->rec[pos].score = score;
    Q_strncpyz(b->rec[pos].date, date, sizeof(b->rec[pos].date));
    b->count++;
    return pos;
}

void OLYR_SetMigration(const char *fromHash, const char *toRules) {
    olyNumMigrations = 0;
    OLYR_AddMigration(fromHash, toRules, "O-26", NULL);
}

void OLYR_AddMigration(const char *fromRules, const char *toRules, const char *label,
                       qboolean (*skip)(const char *key)) {
    if (!fromRules || !fromRules[0] || !toRules || !toRules[0] || !strcmp(fromRules, toRules) ||
        olyNumMigrations >= OLYR_MAX_MIGRATIONS) {
        return;
    }
    Com_Memset(&olyMigrations[olyNumMigrations], 0, sizeof(olyMigrations[0]));
    Q_strncpyz(olyMigrations[olyNumMigrations].from, fromRules, sizeof(olyMigrations[0].from));
    Q_strncpyz(olyMigrations[olyNumMigrations].to, toRules, sizeof(olyMigrations[0].to));
    Q_strncpyz(olyMigrations[olyNumMigrations].label, label ? label : "", sizeof(olyMigrations[0].label));
    olyMigrations[olyNumMigrations].skip = skip;
    olyNumMigrations++;
}

// The new key of a mark saved under older rules (qtrue), and which migration.
static qboolean OLYR_MigratedKey(const char *key, char *out, int size, int *which) {
    int m;

    for (m = 0; m < olyNumMigrations; m++) {
        if (OLY_MigrateKey(key, olyMigrations[m].from, olyMigrations[m].to, out, size) &&
            !(olyMigrations[m].skip && olyMigrations[m].skip(key))) {
            *which = m;
            return qtrue;
        }
    }
    return qfalse;
}

// Gives a player's marks saved under older rules their new keys. A mark whose
// new key the file already has is merged into it: the better score (with its
// date) stays, the attempts add up. Returns how many marks it moved.
static int OLYR_MigrateFile(olyPlayerFile_t *pf) {
    char key[OLY_KEY_LEN];
    int i, m, moved = 0, movedBy[OLYR_MAX_MIGRATIONS] = {0};

    for (i = 0; i < pf->numPB; i++) {
        olyPB_t *pb = &pf->pb[i], *to;

        if (!OLYR_MigratedKey(pb->key, key, sizeof(key), &m)) {
            continue;
        }
        moved++;
        movedBy[m]++;
        to = OLYR_FindPB(pf, key, qfalse);
        if (!to) {
            Q_strncpyz(pb->key, key, sizeof(pb->key));
            continue;
        }
        if (OLYR_Better(key, pb->score, to->score)) {
            to->score = pb->score;
            Q_strncpyz(to->date, pb->date, sizeof(to->date));
        }
        to->attempts += pb->attempts;
        memmove(pb, pb + 1, (pf->numPB - i - 1) * sizeof(olyPB_t));
        pf->numPB--;
        i--;
    }
    for (m = 0; m < olyNumMigrations; m++) {
        olyMigrations[m].moved += movedBy[m];
        olyMigrations[m].files += movedBy[m] > 0;
    }
    return moved;
}

static void OLYR_RebuildPool(olyPool_t pool) {
    static char list[OLYR_LIST_MAX];
    const char *dir = OLYR_Dir(pool);
    char *name;
    int numFiles, i, j, m, players = 0;

    olyNumBoards[pool] = 0;
    olyNumMedalRows[pool] = 0;
    for (m = 0; m < olyNumMigrations; m++) {
        olyMigrations[m].moved = olyMigrations[m].files = 0;
    }
    numFiles = trap_FS_GetFileList(dir, ".json", list, sizeof(list));
    name = list;
    for (i = 0; i < numFiles; i++) {
        int nameLen = (int)strlen(name);

        uint64_t steamId = OLYR_IdFromFileName(pool, name);

        if (steamId && OLYR_Load(pool, steamId, &olyFile) == OLYR_FILE_OK) {
            if (OLYR_MigrateFile(&olyFile)) {
                OLYR_Save(pool, &olyFile);
            }
            players++;
            OLYR_MedalInsert(pool, &olyFile);
            for (j = 0; j < olyFile.numPB; j++) {
                OLYR_BoardInsert(pool, olyFile.pb[j].key, olyFile.steamId, olyFile.lastName,
                                 olyFile.pb[j].score, olyFile.pb[j].date);
            }
        }
        name += nameLen + 1;
    }
    if (players) {
        G_Printf("olympics: %d %s player files, %d record keys\n", players,
                 pool == OLY_POOL_VERIFIED ? "verified" : pool == OLY_POOL_GUID ? "guid" : "unverified",
                 olyNumBoards[pool]);
    }
    for (m = 0; m < olyNumMigrations; m++) {
        if (olyMigrations[m].moved) {
            G_Printf("olympics: %d marks from before %s in %d %s player files now keyed %s\n", olyMigrations[m].moved,
                     olyMigrations[m].label, olyMigrations[m].files,
                     pool == OLY_POOL_VERIFIED ? "verified" : pool == OLY_POOL_GUID ? "guid" : "unverified",
                     olyMigrations[m].to);
        }
    }
}

void OLYR_Init(void) {
    int pool;

    olyBoardsFullWarned = qfalse;
    for (pool = 0; pool < OLY_NUM_POOLS; pool++) {
        OLYR_RebuildPool((olyPool_t)pool);
    }
}

/*
==============================================================================
Public API
==============================================================================
*/

int OLYR_Submit(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int score) {
    olyPB_t *pb;
    int flags = 0;
    int pos;
    char now[24];

    if (!steamId || score == OLY_NO_SCORE) {
        return 0;
    }
    if (OLYR_Load(pool, steamId, &olyFile) == OLYR_FILE_BAD) {
        return 0;
    }
    Q_strncpyz(olyFile.lastName, name, sizeof(olyFile.lastName));
    pb = OLYR_FindPB(&olyFile, key, qtrue);
    if (!pb) {
        G_Printf("olympics: %llu has too many personal bests, mark not saved\n", (unsigned long long)steamId);
        return 0;
    }
    if (!OLYR_Better(key, score, pb->score)) {
        return 0;
    }

    OLYR_Now(now, sizeof(now));
    pb->score = score;
    Q_strncpyz(pb->date, now, sizeof(pb->date));
    OLYR_Save(pool, &olyFile);
    flags |= OLYR_NEW_PB;

    pos = OLYR_BoardInsert(pool, key, steamId, name, score, now);
    if (pos == 0) {
        flags |= OLYR_NEW_RECORD;
    }
    return flags;
}

void OLYR_RoundResult(olyPool_t pool, uint64_t steamId, const char *name, const char *key, int attempts,
                      olyMedal_t medal) {
    olyPB_t *pb;

    olyFileStatus_t status;

    if (!steamId) {
        return;
    }
    status = OLYR_Load(pool, steamId, &olyFile);
    if (status == OLYR_FILE_BAD || (status == OLYR_FILE_MISSING && medal == OLY_MEDAL_NONE)) {
        return;  // an unreadable file, or nothing to add: no file is started for attempts alone
    }
    Q_strncpyz(olyFile.lastName, name, sizeof(olyFile.lastName));
    pb = OLYR_FindPB(&olyFile, key, qfalse);
    if (pb) {
        pb->attempts += attempts;
    }
    switch (medal) {
    case OLY_MEDAL_GOLD: olyFile.gold++; break;
    case OLY_MEDAL_SILVER: olyFile.silver++; break;
    case OLY_MEDAL_BRONZE: olyFile.bronze++; break;
    default: break;
    }
    OLYR_Save(pool, &olyFile);
    if (medal != OLY_MEDAL_NONE) {
        OLYR_MedalInsert(pool, &olyFile);
    }
}

qboolean OLYR_PersonalBest(olyPool_t pool, uint64_t steamId, const char *key, int *score) {
    olyPB_t *pb;

    *score = OLY_NO_SCORE;
    if (!steamId || OLYR_Load(pool, steamId, &olyFile) != OLYR_FILE_OK) {
        return qfalse;
    }
    pb = OLYR_FindPB(&olyFile, key, qfalse);
    if (!pb || pb->score == OLY_NO_SCORE) {
        return qfalse;
    }
    *score = pb->score;
    return qtrue;
}

int OLYR_Board(olyPool_t pool, const char *key, const olyRecord_t **records) {
    olyBoard_t *b = OLYR_FindBoard(pool, key, qfalse);

    *records = b ? b->rec : NULL;
    return b ? b->count : 0;
}

void OLYR_Medals(olyPool_t pool, uint64_t steamId, int *gold, int *silver, int *bronze) {
    *gold = *silver = *bronze = 0;
    if (steamId && OLYR_Load(pool, steamId, &olyFile) == OLYR_FILE_OK) {
        *gold = olyFile.gold;
        *silver = olyFile.silver;
        *bronze = olyFile.bronze;
    }
}

int OLYR_MedalTable(olyPool_t pool, const olyMedalRow_t **rows) {
    if ((int)pool < 0 || pool >= OLY_NUM_POOLS) {
        *rows = NULL;
        return 0;
    }
    *rows = olyMedalTable[pool];
    return olyNumMedalRows[pool];
}

qboolean OLYR_Stats(olyPool_t pool, uint64_t steamId, olyStats_t *stats) {
    int i;

    Com_Memset(stats, 0, sizeof(*stats));
    if (!steamId || OLYR_Load(pool, steamId, &olyFile) != OLYR_FILE_OK) {
        return qfalse;
    }
    stats->gold = olyFile.gold;
    stats->silver = olyFile.silver;
    stats->bronze = olyFile.bronze;
    for (i = 0; i < olyFile.numPB; i++) {
        if (olyFile.pb[i].score != OLY_NO_SCORE) {
            stats->marks++;
        }
        if (olyFile.pb[i].attempts > 0 && stats->attempts < 0x3fffffff - olyFile.pb[i].attempts) {
            stats->attempts += olyFile.pb[i].attempts;
        }
    }
    return qtrue;
}

void OLYR_PrintPersonalBests(gentity_t *ent, olyPool_t pool, uint64_t steamId, const char *eventFilter) {
    char eventName[OLY_KEY_LEN];
    int clientNum = ent - g_entities;
    int i, j, shown = 0;

    if (!steamId || OLYR_Load(pool, steamId, &olyFile) != OLYR_FILE_OK) {
        trap_SendServerCommand(clientNum, "print \"No personal bests saved yet.\n\"");
        return;
    }
    trap_SendServerCommand(clientNum, va("print \"Personal bests%s (medals: %d gold, %d silver, %d bronze)\n\"",
                                         pool == OLY_POOL_VERIFIED ? "" : pool == OLY_POOL_GUID ? " (no Steam id)" : " (unverified)", olyFile.gold,
                                         olyFile.silver, olyFile.bronze));
    for (i = 0; i < olyFile.numPB; i++) {
        const olyPB_t *pb = &olyFile.pb[i];

        for (j = 0; pb->key[j] && pb->key[j] != '@' && j < (int)sizeof(eventName) - 1; j++) {
            eventName[j] = pb->key[j];
        }
        eventName[j] = '\0';
        if (eventFilter && eventFilter[0] && Q_stricmp(eventFilter, eventName)) {
            continue;
        }
        trap_SendServerCommand(clientNum, va("print \"  %-36s %12s  %.10s  %d attempts\n\"", pb->key,
                                             OLY_FormatScore(eventName, pb->score), pb->date, pb->attempts));
        shown++;
    }
    if (!shown) {
        trap_SendServerCommand(clientNum, "print \"  (none)\n\"");
    }
}
