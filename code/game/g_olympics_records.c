// Olympics records: personal bests per Steam id, one JSON file per player,
// and the server top 10 per mark key, rebuilt from those files at map start.
//
// File: olympics/players/<steamid>.json (verified Steam ids)
//       olympics/unverified/players/<steamid>.json (oly_requireSteamAuth 0)
// Key:  <event>@<map or *>#r<rules version>-<physics hash>

#include "g_local.h"
#include "g_json.h"
#include "g_olympics.h"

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
static char olyFileBuf[OLYR_FILE_MAX + 1];

static const char *OLYR_Dir(olyPool_t pool) {
    return pool == OLY_POOL_VERIFIED ? "olympics/players" : "olympics/unverified/players";
}

static const char *OLYR_Path(olyPool_t pool, uint64_t steamId) {
    return va("%s/%llu.json", OLYR_Dir(pool), (unsigned long long)steamId);
}

// A copy written before every save: if the server dies while the main file
// is half written, the copy still holds the same, complete content.
static const char *OLYR_BackupPath(olyPool_t pool, uint64_t steamId) {
    return va("%s/%llu.bak", OLYR_Dir(pool), (unsigned long long)steamId);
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
Minimal JSON reader for the player files (objects, arrays, strings, numbers)
==============================================================================
*/

typedef enum { OJ_NULL, OJ_OBJECT, OJ_ARRAY, OJ_STRING, OJ_NUMBER, OJ_BOOL } ojType_t;

typedef struct {
    ojType_t type;
    const char *key;
    const char *str;
    double num;
    int child;
    int next;
} ojNode_t;

#define OJ_MAX_NODES 2048

static ojNode_t ojNodes[OJ_MAX_NODES];
static int ojCount;
static char *ojP;
static qboolean ojErr;

static void OJ_Skip(void) {
    while (*ojP == ' ' || *ojP == '\t' || *ojP == '\n' || *ojP == '\r') {
        ojP++;
    }
}

// ojP sits on the opening quote; decodes the string in place
static char *OJ_String(void) {
    char *start, *out;

    ojP++;
    start = out = ojP;
    while (*ojP && *ojP != '"') {
        if (*ojP == '\\') {
            ojP++;
            switch (*ojP) {
            case 'n': *out++ = '\n'; break;
            case 't': *out++ = '\t'; break;
            case 'r': *out++ = '\r'; break;
            case 'b': *out++ = '\b'; break;
            case 'f': *out++ = '\f'; break;
            case 'u': {
                int k;
                for (k = 0; k < 4 && ojP[1]; k++) {
                    ojP++;
                }
                *out++ = '?';
                break;
            }
            case '\0':
                ojErr = qtrue;
                return start;
            default:
                *out++ = *ojP;
                break;
            }
            ojP++;
        } else {
            *out++ = *ojP++;
        }
    }
    if (*ojP != '"') {
        ojErr = qtrue;
        return start;
    }
    ojP++;
    *out = '\0';
    return start;
}

static int OJ_Value(const char *key) {
    int idx;

    OJ_Skip();
    if (ojErr || ojCount >= OJ_MAX_NODES) {
        ojErr = qtrue;
        return -1;
    }
    idx = ojCount++;
    Com_Memset(&ojNodes[idx], 0, sizeof(ojNodes[idx]));
    ojNodes[idx].key = key;
    ojNodes[idx].child = -1;
    ojNodes[idx].next = -1;

    if (*ojP == '{' || *ojP == '[') {
        qboolean isObject = (*ojP == '{');
        char close = isObject ? '}' : ']';
        int last = -1;

        ojNodes[idx].type = isObject ? OJ_OBJECT : OJ_ARRAY;
        ojP++;
        OJ_Skip();
        if (*ojP == close) {
            ojP++;
            return idx;
        }
        while (!ojErr) {
            const char *childKey = NULL;
            int c;

            OJ_Skip();
            if (isObject) {
                if (*ojP != '"') {
                    ojErr = qtrue;
                    break;
                }
                childKey = OJ_String();
                OJ_Skip();
                if (*ojP != ':') {
                    ojErr = qtrue;
                    break;
                }
                ojP++;
            }
            c = OJ_Value(childKey);
            if (c < 0) {
                break;
            }
            if (last < 0) {
                ojNodes[idx].child = c;
            } else {
                ojNodes[last].next = c;
            }
            last = c;
            OJ_Skip();
            if (*ojP == ',') {
                ojP++;
                continue;
            }
            if (*ojP == close) {
                ojP++;
                break;
            }
            ojErr = qtrue;
        }
    } else if (*ojP == '"') {
        ojNodes[idx].type = OJ_STRING;
        ojNodes[idx].str = OJ_String();
    } else if (!Q_strncmp(ojP, "true", 4) || !Q_strncmp(ojP, "false", 5)) {
        ojNodes[idx].type = OJ_BOOL;
        ojNodes[idx].num = (*ojP == 't') ? 1 : 0;
        ojP += (*ojP == 't') ? 4 : 5;
    } else if (!Q_strncmp(ojP, "null", 4)) {
        ojNodes[idx].type = OJ_NULL;
        ojP += 4;
    } else {
        char num[64];
        int n = 0;

        while ((*ojP >= '0' && *ojP <= '9') || *ojP == '-' || *ojP == '+' || *ojP == '.' ||
               *ojP == 'e' || *ojP == 'E') {
            if (n < (int)sizeof(num) - 1) {
                num[n++] = *ojP;
            }
            ojP++;
        }
        num[n] = '\0';
        if (!n) {
            ojErr = qtrue;
            return -1;
        }
        ojNodes[idx].type = OJ_NUMBER;
        ojNodes[idx].num = atof(num);
    }
    return ojErr ? -1 : idx;
}

static int OJ_Parse(char *text) {
    ojCount = 0;
    ojErr = qfalse;
    ojP = text;
    return OJ_Value(NULL);
}

static int OJ_Get(int obj, const char *key) {
    int c;

    if (obj < 0 || ojNodes[obj].type != OJ_OBJECT) {
        return -1;
    }
    for (c = ojNodes[obj].child; c >= 0; c = ojNodes[c].next) {
        if (ojNodes[c].key && !strcmp(ojNodes[c].key, key)) {
            return c;
        }
    }
    return -1;
}

static int OJ_Int(int obj, const char *key, int def) {
    int n = OJ_Get(obj, key);

    return (n >= 0 && ojNodes[n].type == OJ_NUMBER) ? (int)ojNodes[n].num : def;
}

static const char *OJ_Str(int obj, const char *key, const char *def) {
    int n = OJ_Get(obj, key);

    return (n >= 0 && ojNodes[n].type == OJ_STRING) ? ojNodes[n].str : def;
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
    J_SetString(root, "steamId", va("%llu", (unsigned long long)pf->steamId));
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

static void OLYR_RebuildPool(olyPool_t pool) {
    static char list[OLYR_LIST_MAX];
    const char *dir = OLYR_Dir(pool);
    char *name;
    int numFiles, i, j, players = 0;

    olyNumBoards[pool] = 0;
    numFiles = trap_FS_GetFileList(dir, ".json", list, sizeof(list));
    name = list;
    for (i = 0; i < numFiles; i++) {
        int nameLen = (int)strlen(name);

        uint64_t steamId = (uint64_t)strtoull(name, NULL, 10);

        if (steamId && OLYR_Load(pool, steamId, &olyFile) == OLYR_FILE_OK) {
            players++;
            for (j = 0; j < olyFile.numPB; j++) {
                OLYR_BoardInsert(pool, olyFile.pb[j].key, olyFile.steamId, olyFile.lastName,
                                 olyFile.pb[j].score, olyFile.pb[j].date);
            }
        }
        name += nameLen + 1;
    }
    if (players) {
        G_Printf("olympics: %d %s player files, %d record keys\n", players,
                 pool == OLY_POOL_VERIFIED ? "verified" : "unverified", olyNumBoards[pool]);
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

    if (!steamId) {
        return;
    }
    if (OLYR_Load(pool, steamId, &olyFile) != OLYR_FILE_OK) {
        return;  // no stored mark this round (or an unreadable file): nothing to add to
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

void OLYR_PrintPersonalBests(gentity_t *ent, olyPool_t pool, uint64_t steamId, const char *eventFilter) {
    char eventName[OLY_KEY_LEN];
    int clientNum = ent - g_entities;
    int i, j, shown = 0;

    if (!steamId || OLYR_Load(pool, steamId, &olyFile) != OLYR_FILE_OK) {
        trap_SendServerCommand(clientNum, "print \"No personal bests saved yet.\n\"");
        return;
    }
    trap_SendServerCommand(clientNum, va("print \"Personal bests%s (medals: %d gold, %d silver, %d bronze)\n\"",
                                         pool == OLY_POOL_VERIFIED ? "" : " (unverified)", olyFile.gold,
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
