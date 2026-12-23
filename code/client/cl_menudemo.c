/*
===========================================================================
Copyright (C) 2026 OpenQL contributors

This file is part of OpenQL source code.

OpenQL source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenQL source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenQL source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

/*
The main menu's backdrop: the player's own frags, in slow motion, behind the
menu.

The menu itself is never held up: the demos play in the hidden child of the
demo window (cl_demowindow.c), without sound, and the menu draws its frames
under itself.  Here, the two halves of it:

- in the game: an index of the frags of the recent demos, kept in a file and
  filled a little at a time while the menu is up; from it, which frags of
  which demos (the best ones of the map that has the most demos with any);
  when the child runs and when it does not, the fade, the label;
- in the child: the frags it was told to show of the demo it was given (or,
  with none, the ones it picks itself), and for each a handful of cameras of
  the director (cg_director.c), a new one every few seconds.
*/

#include "client.h"
#include "../qcommon/json.h"

enum { MD_LOADING, MD_PLAYING, MD_DONE };

#define MD_MAX_DEMOS 4096
#define MD_RECENT 48
#define MD_START_DELAY 1200   // of menu before the child is started
#define MD_EASE_OUT 700       // real ms of deceleration before a seek
#define MD_LOAD_TIMEOUT 45000
#define MD_MAX_MISSES 8       // demos in a row with nothing to show: no more of it this session

#define MD_INDEX_FILE "menudemo_index.json"
#define MD_INDEX_VERSION 1
#define MD_INDEX_MAX 500      // demos the index keeps, the most recent ones
#define MD_INDEX_FRAGS 128    // of one demo
#define MD_SCAN_SLICE 2       // ms of a frame spent reading a demo for the index
#define MD_SCAN_EVERY 16      // ms from one such slice to the next
#define MD_SAVE_EVERY 5000    // ms between two writes of the index while it fills
#define MD_BAD_RETRY (7 * 24 * 3600)  // seconds until a demo the child could not show is tried again
#define MD_PLAYLIST 24        // frags picked at a time

#define MD_MAX_FRAGS 256
#define MD_MOD_ROCKET 6
#define MD_MOD_ROCKET_SPLASH 7
#define MD_MOD_GRENADE 4
#define MD_MOD_GRENADE_SPLASH 5
#define MD_MOD_PLASMA 8
#define MD_MOD_PLASMA_SPLASH 9
#define MD_MOD_RAILGUN 10
#define MD_MOD_BFG 12
#define MD_MOD_GAUNTLET 2

static cvar_t* cl_menuDemo;
static cvar_t* cl_menuDemoIndex;
static cvar_t* cl_menuDemoSpeed;
static cvar_t* cl_menuDemoReplay;
static cvar_t* cl_menuDemoCamTime;
static cvar_t* cl_menuDemoCams;
static cvar_t* cl_menuDemoClips;
static cvar_t* cl_menuDemoCam;

/*
=============================================================================
the frags worth showing, for both halves
=============================================================================
*/

typedef struct {
    int time, victim, mod;
    float score;
    int id;  // in the game: which frag of its demo
} mdFrag_t;

static float CL_MenuDemoRandom(float a, float b) {
    return a + (b - a) * (float)(rand() & 0x7fff) / 32767.0f;
}

// not at the very start or end of the demo: the cameras need some of it on both sides
static qboolean CL_MenuDemoUsable(int time, int victim, int length) {
    return victim >= 0 && victim < MAX_CLIENTS && time > 4000 && time < length - 3000;
}

static int CL_MenuDemoByScore(const void* a, const void* b) {
    float d = ((const mdFrag_t*)b)->score - ((const mdFrag_t*)a)->score;

    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static int CL_MenuDemoByClipTime(const void* a, const void* b) {
    return ((const mdFrag_t*)a)->time - ((const mdFrag_t*)b)->time;
}

// the frags of one demo: several in a row before one alone, the hard weapons before the easy ones, and some luck
static void CL_MenuDemoScore(mdFrag_t* frags, int n) {
    int i, j;

    for (i = 0; i < n; i++) {
        float score = 1.0f;

        for (j = 0; j < n; j++) {
            if (j != i && abs(frags[j].time - frags[i].time) < 4000) {
                score += 1.5f;
            }
        }
        switch (frags[i].mod) {
            case MD_MOD_RAILGUN:
            case MD_MOD_ROCKET:
            case MD_MOD_GRENADE:
            case MD_MOD_BFG:
                score += 1.5f;
                break;
            case MD_MOD_GAUNTLET:
                score += 2.5f;
                break;
            case MD_MOD_ROCKET_SPLASH:
            case MD_MOD_PLASMA:
                score += 0.5f;
                break;
        }
        frags[i].score = score + CL_MenuDemoRandom(0.0f, 2.0f);
    }
}

// the best `want` of the scored frags of one demo, in the order they happened (the frags are left in order of score)
static int CL_MenuDemoPick(mdFrag_t* frags, int n, mdFrag_t* clips, int want) {
    int i, j, count = 0;

    qsort(frags, n, sizeof(frags[0]), CL_MenuDemoByScore);
    // (not two of the same burst: the second would be the first again)
    for (i = 0; i < n && count < want; i++) {
        for (j = 0; j < count; j++) {
            if (abs(clips[j].time - frags[i].time) < 3000) {
                break;
            }
        }
        if (j == count) {
            clips[count++] = frags[i];
        }
    }
    qsort(clips, count, sizeof(clips[0]), CL_MenuDemoByClipTime);
    return count;
}

// "time:victim:means of death ...", as the demo scan leaves them in cl_demoFragInfo and as the index keeps them
static int CL_MenuDemoParse(const char* p, mdFrag_t* frags, int max) {
    int n = 0;

    while (*p && n < max) {
        int t = 0, victim = -1, mod = 0;

        if (sscanf(p, "%d:%d:%d", &t, &victim, &mod) == 3) {
            frags[n].time = t;
            frags[n].victim = victim;
            frags[n].mod = mod;
            frags[n].score = 0.0f;
            frags[n].id = n;
            n++;
        }
        while (*p && *p != ' ') {
            p++;
        }
        while (*p == ' ') {
            p++;
        }
    }
    return n;
}

/*
=============================================================================
in the game: the index of the frags of the recent demos

One entry per demo, the most recent first.  What the file says of a demo
holds for as long as its name, size and time of writing are the same; the
others are read again, one at a time and a slice of a frame at a time, only
while the menu is up.
=============================================================================
*/

typedef struct {
    int time;
    short victim;
    byte mod;
    byte shown;  // times this session, so that the next pick prefers another
} mdIndexFrag_t;

typedef struct {
    char name[MAX_QPATH];
    char map[MAX_QPATH];
    int time, size;    // of the file
    int length;        // of the demo, ms
    int bad;           // when the child could not show it (seconds), 0: never
    qboolean scanned;  // its frags are known
    qboolean header;   // its map has been asked for
    int numFrags;
    mdIndexFrag_t frags[MD_INDEX_FRAGS];
} mdEntry_t;

static mdEntry_t* mdIndex;
static int mdIndexCount;
static qboolean mdIndexLoaded, mdIndexDirty;
static int mdIndexSaved, mdScanAt;

static void CL_MenuDemoClean(char* s) {
    for (; *s; s++) {
        if (*s == '"' || *s == '\\' || (byte)*s < ' ') {
            *s = '_';
        }
    }
}

static void CL_MenuDemoIndexLoad(void) {
    static char text[MD_INDEX_FRAGS * 24];
    static mdFrag_t frags[MD_INDEX_FRAGS];
    union {
        char* c;
        void* v;
    } buf;
    const char *json, *end, *d;
    int len, i;

    mdIndexLoaded = qtrue;
    mdIndex = Z_Malloc(MD_INDEX_MAX * sizeof(*mdIndex));
    mdIndexCount = 0;
    if (!cl_menuDemoIndex->integer) {
        return;
    }
    buf.v = NULL;
    len = FS_ReadFile(MD_INDEX_FILE, &buf.v);
    if (!buf.v) {
        return;
    }
    json = buf.c;
    end = json + MAX(len, 0);
    if (JSON_ValueGetInt(JSON_ObjectGetNamedValue(json, end, "version"), end) == MD_INDEX_VERSION) {
        for (d = JSON_ArrayGetFirstValue(JSON_ObjectGetNamedValue(json, end, "demos"), end); d && mdIndexCount < MD_INDEX_MAX;
             d = JSON_ArrayGetNextValue(d, end)) {
            mdEntry_t* e = &mdIndex[mdIndexCount];

            Com_Memset(e, 0, sizeof(*e));
            JSON_ValueGetString(JSON_ObjectGetNamedValue(d, end, "name"), end, e->name, sizeof(e->name));
            if (!e->name[0] || strpbrk(e->name, "\";\r\n\\")) {
                continue;
            }
            e->size = JSON_ValueGetInt(JSON_ObjectGetNamedValue(d, end, "size"), end);
            e->time = JSON_ValueGetInt(JSON_ObjectGetNamedValue(d, end, "mtime"), end);
            e->length = JSON_ValueGetInt(JSON_ObjectGetNamedValue(d, end, "length"), end);
            e->bad = JSON_ValueGetInt(JSON_ObjectGetNamedValue(d, end, "bad"), end);
            JSON_ValueGetString(JSON_ObjectGetNamedValue(d, end, "frags"), end, text, sizeof(text));
            e->numFrags = CL_MenuDemoParse(text, frags, MD_INDEX_FRAGS);
            for (i = 0; i < e->numFrags; i++) {
                e->frags[i].time = frags[i].time;
                e->frags[i].victim = (short)frags[i].victim;
                e->frags[i].mod = (byte)frags[i].mod;
            }
            JSON_ValueGetString(JSON_ObjectGetNamedValue(d, end, "map"), end, e->map, sizeof(e->map));
            CL_MenuDemoClean(e->map);
            e->scanned = e->header = qtrue;
            mdIndexCount++;
        }
    }
    FS_FreeFile(buf.v);
}

// one demo a line; the map last, so that no name of a map can be taken for a key
static void CL_MenuDemoIndexSave(void) {
    fileHandle_t f;
    int i, j, n = 0;

    mdIndexDirty = qfalse;
    mdIndexSaved = Sys_Milliseconds();
    if (!cl_menuDemoIndex->integer || !mdIndex) {
        return;
    }
    f = FS_FOpenFileWrite(MD_INDEX_FILE);
    if (!f) {
        return;
    }
    FS_Printf(f, "{\"version\":%d,\"demos\":[", MD_INDEX_VERSION);
    for (i = 0; i < mdIndexCount; i++) {
        const mdEntry_t* e = &mdIndex[i];

        if (!e->scanned) {
            continue;
        }
        FS_Printf(f, "%s\n{\"name\":\"%s\",\"size\":%d,\"mtime\":%d,\"length\":%d,\"bad\":%d,\"frags\":\"", n++ ? "," : "", e->name,
                  e->size, e->time, e->length, e->bad);
        for (j = 0; j < e->numFrags; j++) {
            FS_Printf(f, "%s%d:%d:%d", j ? " " : "", e->frags[j].time, e->frags[j].victim, e->frags[j].mod);
        }
        FS_Printf(f, "\",\"map\":\"%s\"}", e->map);
    }
    FS_Printf(f, "\n]}\n");
    FS_FCloseFile(f);
}

typedef struct {
    char name[MAX_QPATH];
    int time, size;
} mdFile_t;

static int CL_MenuDemoByTime(const void* a, const void* b) {
    const mdFile_t *fa = a, *fb = b;

    return fa->time != fb->time ? (fb->time > fa->time ? 1 : -1) : Q_stricmp(fa->name, fb->name);
}

// the index against the demos there are now: what is known of those that have not changed stays, the rest goes
static void CL_MenuDemoSync(void) {
    char ext[16];
    char** files;
    int count, i, j, n = 0, kept = 0, known = 0;
    mdFile_t* all;
    mdEntry_t* old;
    int oldCount;

    if (!mdIndexLoaded) {
        CL_MenuDemoIndexLoad();
    }
    CL_DemoFragScanStop();
    old = mdIndex;
    oldCount = mdIndexCount;
    mdIndex = Z_Malloc(MD_INDEX_MAX * sizeof(*mdIndex));
    mdIndexCount = 0;

    Com_sprintf(ext, sizeof(ext), ".%s%d", DEMOEXT, PROTOCOL_VERSION);
    files = FS_ListFiles("demos", ext, &count);
    if (files) {
        count = MIN(count, MD_MAX_DEMOS);
        all = Z_Malloc(MAX(count, 1) * sizeof(*all));
        for (i = 0; i < count; i++) {
            if (strlen(files[i]) >= sizeof(all[n].name) || strpbrk(files[i], "\";\r\n\\")) {
                continue;
            }
            Q_strncpyz(all[n].name, files[i], sizeof(all[n].name));
            all[n].time = FS_FileStat(va("demos/%s", files[i]), &all[n].size);
            n++;
        }
        FS_FreeFileList(files);
        qsort(all, n, sizeof(*all), CL_MenuDemoByTime);
        n = MIN(n, MD_INDEX_MAX);
        for (i = 0; i < n; i++) {
            mdEntry_t* e = &mdIndex[mdIndexCount++];

            for (j = 0; j < oldCount; j++) {
                if (old[j].time == all[i].time && old[j].size == all[i].size && !strcmp(old[j].name, all[i].name)) {
                    break;
                }
            }
            if (j < oldCount) {
                *e = old[j];
                kept += e->scanned;
            } else {
                Q_strncpyz(e->name, all[i].name, sizeof(e->name));
                e->time = all[i].time;
                e->size = all[i].size;
            }
        }
        Z_Free(all);
    }
    for (j = 0; j < oldCount; j++) {
        known += old[j].scanned;
    }
    Z_Free(old);
    if (kept < known) {
        mdIndexDirty = qtrue;  // demos that are gone, or are not what they were
    }
}

static qboolean CL_MenuDemoUnread(void) {
    int i;

    if (!cl_menuDemoIndex->integer) {
        return qfalse;
    }
    for (i = 0; i < mdIndexCount; i++) {
        if (!mdIndex[i].scanned) {
            return qtrue;
        }
    }
    return qfalse;
}

static void CL_MenuDemoHeader(mdEntry_t* e) {
    char info[MAX_INFO_STRING];

    if (e->header) {
        return;
    }
    e->header = qtrue;
    e->map[0] = '\0';
    if (CL_DemoInfo(e->name, info, sizeof(info))) {
        Q_strncpyz(e->map, Info_ValueForKey(info, "map"), sizeof(e->map));
        CL_MenuDemoClean(e->map);
    }
}

// a slice of the most recent demo the index does not know yet
static void CL_MenuDemoIndexFrame(int now) {
    static demoFrag_t frags[MAX_DEMO_SCAN_FRAGS];
    mdEntry_t* e = NULL;
    int i, n = 0, length = 0;

    if (!cl_menuDemoIndex->integer || !mdIndex) {
        return;
    }
    if (now - mdScanAt < MD_SCAN_EVERY && now >= mdScanAt) {
        return;
    }
    for (i = 0; i < mdIndexCount; i++) {
        if (!mdIndex[i].scanned) {
            e = &mdIndex[i];
            break;
        }
    }
    if (!e) {
        if (mdIndexDirty) {
            CL_MenuDemoIndexSave();
        }
        return;
    }
    mdScanAt = now;
    if (!CL_DemoFragScan(va("demos/%s", e->name), MD_SCAN_SLICE, frags, ARRAY_LEN(frags), &n, &length)) {
        return;
    }
    CL_MenuDemoHeader(e);
    e->length = length;
    e->numFrags = MIN(n, MD_INDEX_FRAGS);
    for (i = 0; i < e->numFrags; i++) {
        e->frags[i].time = frags[i].time;
        e->frags[i].victim = (short)frags[i].victim;
        e->frags[i].mod = (byte)frags[i].mod;
        e->frags[i].shown = 0;
    }
    e->bad = 0;
    e->scanned = qtrue;
    mdIndexDirty = qtrue;
    if (now - mdIndexSaved > MD_SAVE_EVERY || now < mdIndexSaved) {
        CL_MenuDemoIndexSave();
    }
}

static mdEntry_t* CL_MenuDemoEntry(const char* name) {
    int i;

    for (i = 0; i < mdIndexCount; i++) {
        if (!strcmp(mdIndex[i].name, name)) {
            return &mdIndex[i];
        }
    }
    return NULL;
}

/*
=============================================================================
in the game: what plays
=============================================================================
*/

typedef struct {
    char name[MAX_QPATH];
    char map[MAX_QPATH];
    int time;
} mdDemo_t;

// a frag picked from the index
typedef struct {
    short demo, frag;
    float score;
    int order;
} mdPick_t;

static mdPick_t mdPlay[MD_PLAYLIST];
static int mdPlayCount, mdPlayNext;
static mdDemo_t mdQueue[MD_RECENT];  // without an index: whole demos, the child picks the frags
static int mdQueued, mdNext;
static qboolean mdPlayed;   // since the demos were last listed
static qboolean mdNothing;  // listed, and nothing to play in them
static int mdSince, mdAsked, mdLastFrame;
static int mdMisses;
static qboolean mdGaveUp, mdWasLive;
static float mdFade;
static char mdCurrent[MAX_QPATH];
static int mdCurrentTime;
static qboolean mdCurrentPicked;  // its frags were picked here, from the index

static qboolean CL_MenuDemoMapInstalled(const char* map) {
    static char known[32][MAX_QPATH];
    static qboolean there[32];
    static int count, since;
    int i, now = Sys_Milliseconds();

    if (now - since > 2000 || now < since) {
        count = 0;  // (asked for again every time the frags are picked, not for every demo of the map)
        since = now;
    }
    for (i = 0; i < count; i++) {
        if (!Q_stricmp(known[i], map)) {
            return there[i];
        }
    }
    i = count < (int)ARRAY_LEN(known) ? count++ : 0;
    Q_strncpyz(known[i], map, sizeof(known[i]));
    there[i] = map[0] && FS_ReadFile(va("maps/%s.bsp", map), NULL) > 0 ? qtrue : qfalse;
    return there[i];
}

static int CL_MenuDemoByPick(const void* a, const void* b) {
    float d = ((const mdPick_t*)b)->score - ((const mdPick_t*)a)->score;

    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static int CL_MenuDemoByOrder(const void* a, const void* b) {
    const mdPick_t *pa = a, *pb = b;

    return pa->order != pb->order ? pa->order - pb->order : mdIndex[pa->demo].frags[pa->frag].time - mdIndex[pb->demo].frags[pb->frag].time;
}

// The best frags the index has of the map that has the most recent demos with
// any: of each demo its best few, of all of those the best, and then demo by
// demo, so that the child changes demo as seldom as it can.
static void CL_MenuDemoPlaylist(void) {
    static mdPick_t pool[MD_INDEX_MAX * DW_BACKDROP_CLIPS];
    static byte usable[MD_INDEX_MAX];
    static mdFrag_t frags[MD_INDEX_FRAGS];
    mdFrag_t clips[DW_BACKDROP_CLIPS];
    int want = Com_Clamp(1, DW_BACKDROP_CLIPS, cl_menuDemoClips->integer);
    int i, j, k, n, count, recent = 0, best = -1, bestCount = 0, pooled = 0, now = (int)time(NULL);

    mdPlayCount = mdPlayNext = 0;
    if (!cl_menuDemoIndex->integer) {
        return;
    }
    for (i = 0; i < mdIndexCount; i++) {
        const mdEntry_t* e = &mdIndex[i];

        usable[i] = 0;
        if (!e->scanned || !e->map[0] || (e->bad && now - e->bad < MD_BAD_RETRY && now >= e->bad)) {
            continue;
        }
        for (j = 0; j < e->numFrags && !CL_MenuDemoUsable(e->frags[j].time, e->frags[j].victim, e->length); j++) {
        }
        usable[i] = j < e->numFrags && CL_MenuDemoMapInstalled(e->map);
    }
    for (i = 0; i < mdIndexCount && recent < MD_RECENT; i++) {
        int same = 0, seen = 0;

        if (!usable[i]) {
            continue;
        }
        recent++;
        for (j = 0; j < mdIndexCount && seen < MD_RECENT; j++) {
            if (usable[j]) {
                seen++;
                same += !Q_stricmp(mdIndex[i].map, mdIndex[j].map);
            }
        }
        if (same > bestCount) {
            bestCount = same;
            best = i;
        }
    }
    if (best < 0) {
        return;
    }
    for (i = 0; i < mdIndexCount; i++) {
        const mdEntry_t* e = &mdIndex[i];

        if (!usable[i] || Q_stricmp(e->map, mdIndex[best].map)) {
            continue;
        }
        n = 0;
        for (j = 0; j < e->numFrags; j++) {
            if (CL_MenuDemoUsable(e->frags[j].time, e->frags[j].victim, e->length)) {
                frags[n].time = e->frags[j].time;
                frags[n].victim = e->frags[j].victim;
                frags[n].mod = e->frags[j].mod;
                frags[n].id = j;
                n++;
            }
        }
        CL_MenuDemoScore(frags, n);
        for (j = 0; j < n; j++) {
            frags[j].score -= 3.0f * e->frags[frags[j].id].shown;
        }
        count = CL_MenuDemoPick(frags, n, clips, want);
        for (j = 0; j < count; j++) {
            pool[pooled].demo = (short)i;
            pool[pooled].frag = (short)clips[j].id;
            pool[pooled].score = clips[j].score;
            pooled++;
        }
    }
    qsort(pool, pooled, sizeof(pool[0]), CL_MenuDemoByPick);
    mdPlayCount = MIN(pooled, MD_PLAYLIST);
    for (i = 0; i < mdPlayCount; i++) {
        mdPlay[i] = pool[i];
        mdPlay[i].order = i;
        for (k = 0; k < i; k++) {
            if (mdPlay[k].demo == mdPlay[i].demo) {
                mdPlay[i].order = mdPlay[k].order;  // with the best one of its demo
                break;
            }
        }
    }
    qsort(mdPlay, mdPlayCount, sizeof(mdPlay[0]), CL_MenuDemoByOrder);
}

// Without frags picked from the index (it knows none yet, or cl_menuDemoIndex
// is 0): the recent demos of the map that has the most of them, in any order,
// and the child picks the frags of each.  Never a demo the index has read:
// what that one has to show, if anything, is picked from the index.
static void CL_MenuDemoList(void) {
    mdEntry_t* recent[MD_RECENT];
    int i, j, n = 0, best = -1, bestCount = 0;

    mdQueued = mdNext = 0;
    for (i = 0; i < mdIndexCount && i < MD_RECENT; i++) {
        mdEntry_t* e = &mdIndex[i];

        if (e->scanned && cl_menuDemoIndex->integer) {
            continue;
        }
        CL_MenuDemoHeader(e);
        if (e->map[0]) {
            recent[n++] = e;
        }
    }
    for (i = 0; i < n; i++) {
        int same = 0;

        for (j = 0; j < n; j++) {
            same += !Q_stricmp(recent[i]->map, recent[j]->map);
        }
        if (same > bestCount) {
            bestCount = same;
            best = i;
        }
    }
    if (best < 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (!Q_stricmp(recent[i]->map, recent[best]->map)) {
            Q_strncpyz(mdQueue[mdQueued].name, recent[i]->name, sizeof(mdQueue[mdQueued].name));
            Q_strncpyz(mdQueue[mdQueued].map, recent[i]->map, sizeof(mdQueue[mdQueued].map));
            mdQueue[mdQueued].time = recent[i]->time;
            mdQueued++;
        }
    }
    for (i = mdQueued - 1; i > 0; i--) {
        mdDemo_t t;

        j = rand() % (i + 1);
        t = mdQueue[i];
        mdQueue[i] = mdQueue[j];
        mdQueue[j] = t;
    }
}

static void CL_MenuDemoLabel(void) {
    char name[MAX_QPATH], date[32];
    char* ext;
    time_t t;
    struct tm* tm;

    if (!mdCurrent[0] || mdFade <= 0.0f) {
        Cvar_Set("cl_menuDemoLabel", "");
        return;
    }
    Q_strncpyz(name, mdCurrent, sizeof(name));
    ext = strrchr(name, '.');
    if (ext) {
        *ext = '\0';
    }
    date[0] = '\0';
    t = (time_t)mdCurrentTime;
    tm = t ? localtime(&t) : NULL;
    if (tm) {
        strftime(date, sizeof(date), "%d/%m/%Y", tm);
    }
    Cvar_Set("cl_menuDemoLabel", date[0] ? va("%s  ·  %s", name, date) : name);
}

static qboolean CL_MenuDemoSend(const char* name, int time, const demoFrag_t* clips, int numClips) {
    if (!CL_DemoWindowBackdropPlay(name, clips, numClips)) {
        return qfalse;
    }
    Q_strncpyz(mdCurrent, name, sizeof(mdCurrent));
    mdCurrentTime = time;
    mdCurrentPicked = numClips > 0 ? qtrue : qfalse;
    mdAsked = Sys_Milliseconds();
    mdWasLive = qfalse;
    mdPlayed = qtrue;
    Com_DPrintf("menu demo: %s, %d frags picked\n", name, numClips);
    return qtrue;
}

static qboolean CL_MenuDemoPlayNext(void) {
    demoFrag_t clips[DW_BACKDROP_CLIPS];

    mdNothing = qfalse;
    // (whole demos only until the index has frags to pick from)
    if (mdPlayNext >= mdPlayCount && (mdNext >= mdQueued || cl_menuDemoIndex->integer)) {
        if (mdPlayed || !mdIndex) {
            CL_MenuDemoSync();  // (it was done when the menu came up; since then there may be others)
            mdPlayed = qfalse;
        }
        mdQueued = mdNext = 0;
        CL_MenuDemoPlaylist();
        if (!mdPlayCount) {
            CL_MenuDemoList();
        }
        mdNothing = !mdPlayCount && !mdQueued && !CL_MenuDemoUnread();
    }
    // the frags picked of one demo, then those of the next
    while (mdPlayNext < mdPlayCount) {
        mdEntry_t* e = &mdIndex[mdPlay[mdPlayNext].demo];
        int first = mdPlayNext, n = 0;

        for (; mdPlayNext < mdPlayCount && mdPlay[mdPlayNext].demo == mdPlay[first].demo && n < DW_BACKDROP_CLIPS; mdPlayNext++) {
            mdIndexFrag_t* f = &e->frags[mdPlay[mdPlayNext].frag];

            clips[n].time = f->time;
            clips[n].victim = f->victim;
            clips[n].mod = f->mod;
            n++;
        }
        if (CL_MenuDemoSend(e->name, e->time, clips, n)) {
            for (; first < mdPlayNext; first++) {
                mdIndexFrag_t* f = &e->frags[mdPlay[first].frag];

                f->shown += f->shown < 255;
            }
            return qtrue;
        }
    }
    while (mdNext < mdQueued) {
        int i = mdNext++;

        if (CL_MenuDemoSend(mdQueue[i].name, mdQueue[i].time, NULL, 0)) {
            return qtrue;
        }
    }
    return qfalse;
}

static void CL_MenuDemoOff(void) {
    if (CL_DemoWindowBackdropRunning()) {
        CL_DemoWindowBackdropStop();
    }
    if (mdFade != 0.0f || mdCurrent[0]) {
        mdFade = 0.0f;
        mdCurrent[0] = '\0';
        Cvar_Set("cl_menuDemoFade", "0");
        Cvar_Set("cl_menuDemoLabel", "");
    }
    if (mdSince) {
        // (the frags picked are of the index as it is now, and that is listed again when the menu comes back)
        mdPlayCount = mdPlayNext = mdQueued = mdNext = 0;
        CL_DemoFragScanStop();
        if (mdIndexDirty) {
            CL_MenuDemoIndexSave();
        }
    }
    mdSince = 0;
}

void CL_MenuDemoFrame(void) {
    int now = Sys_Milliseconds(), state, dt;
    qboolean live;

    if (com_demoWindowParent) {
        return;
    }
    if (!cl_menuDemo->integer || mdGaveUp || clc.state != CA_DISCONNECTED || !uivm || !(Key_GetCatcher() & KEYCATCH_UI) ||
        com_sv_running->integer || !cls.rendererStarted || CL_DemoWindowOpen() || com_minimized->integer) {
        CL_MenuDemoOff();
        if (!cl_menuDemo->integer || clc.state != CA_DISCONNECTED) {
            mdGaveUp = qfalse;  // turning it on again is asking again, and after a game there may be new demos
            mdMisses = 0;
        }
        return;
    }
    dt = mdLastFrame ? MIN(now - mdLastFrame, 200) : 0;
    mdLastFrame = now;
    if (!mdSince) {
        mdSince = now;
        CL_MenuDemoSync();
        mdPlayed = qfalse;
    }
    CL_MenuDemoIndexFrame(now);

    if (!CL_DemoWindowBackdropRunning()) {
        mdFade = 0.0f;
        Cvar_Set("cl_menuDemoFade", "0");
        if (now - mdSince >= MD_START_DELAY && !CL_MenuDemoPlayNext()) {
            mdSince = now + 5000;  // nothing to play, or the window is on its way out: later
            if (mdNothing) {
                mdGaveUp = qtrue;
            }
        }
        return;
    }

    state = CL_DemoWindowBackdropState();
    live = (state & 0x100) ? qtrue : qfalse;
    if (live) {
        mdWasLive = qtrue;
        mdMisses = 0;
    }
    if ((state & 0xff) == MD_DONE || (!mdWasLive && now - mdAsked > MD_LOAD_TIMEOUT)) {
        if (!mdWasLive && (state & 0xff) == MD_DONE && mdCurrentPicked) {
            // it has frags and the child showed none: not again for a while
            mdEntry_t* e = CL_MenuDemoEntry(mdCurrent);

            if (e) {
                e->bad = (int)time(NULL);
                Com_DPrintf("menu demo: %s showed nothing\n", mdCurrent);
                mdIndexDirty = qtrue;
            }
        }
        if (!mdWasLive && ++mdMisses >= MD_MAX_MISSES) {
            mdGaveUp = qtrue;
            CL_MenuDemoOff();
            return;
        }
        if (!CL_MenuDemoPlayNext()) {
            CL_MenuDemoOff();
            mdSince = now + 5000;
            return;
        }
    }

    // Keep the visible backdrop in place during seeks and between demos.
    // The demo window replaces it once the child publishes the new shot.
    if (live || mdFade > 0.0f) {
        mdFade = MIN(1.0f, mdFade + dt / 900.0f);
    }
    Cvar_Set("cl_menuDemoFade", va("%.3f", mdFade));
    CL_MenuDemoLabel();
}

void CL_MenuDemoDraw(void) {
    if (com_demoWindowParent || mdFade <= 0.0f) {
        return;
    }
    if (!CL_DemoWindowBackdropDraw()) {
        mdFade = 0.0f;
        Cvar_Set("cl_menuDemoFade", "0");
    }
}

/*
=============================================================================
in the child: the director
=============================================================================
*/

typedef enum { MC_IDLE, MC_WAIT, MC_SEEK, MC_PLAY, MC_DONE } mdChild_t;
enum { CAM_ORBIT, CAM_CHASE, CAM_VICTIM_EYE, CAM_FIRST_PERSON, CAM_FOLLOW, CAM_VERTIGO, CAM_MISSILE, CAM_SPIN, CAM_RIDE, CAM_COUNT };

static mdChild_t mcState;
static int mcSince, mcFrames;
static mdFrag_t mcClips[DW_BACKDROP_CLIPS];
static int mcNumClips, mcClip, mcCam;
static demoFrag_t mcGiven[DW_BACKDROP_CLIPS];  // the frags the game picked for this demo
static int mcNumGiven;
static int mcT0, mcT1;  // of the camera on screen, demo ms
static int mcUsed;      // camera types this clip has had
static float mcSpeed;
static qboolean mcEaseOut;
static int mcEaseStart;

static void CL_MenuDemoChildDone(void) {
    mcState = MC_DONE;
    if (cgvm) {
        Cbuf_AddText("dc clear\n");
    }
    Cvar_Set("timescale", "1");
    CL_DemoWindowBackdropReport(MD_DONE, qfalse);
}

void CL_MenuDemoChildLoad(void) {
    mcState = MC_WAIT;
    mcSince = Sys_Milliseconds();
    mcFrames = 0;
    mcNumGiven = CL_DemoWindowBackdropClips(mcGiven, ARRAY_LEN(mcGiven));
    Cvar_Set("timescale", "1");
    CL_DemoWindowBackdropReport(MD_LOADING, qfalse);
}

// the frags to show: the ones the game picked from its index, or else the best of this demo
static void CL_MenuDemoPlan(void) {
    static mdFrag_t frags[MD_MAX_FRAGS];
    char info[MAX_STRING_CHARS];
    int n = 0, i, count, length = Cvar_VariableIntegerValue("cl_demoLength");
    int want = Com_Clamp(1, ARRAY_LEN(mcClips), cl_menuDemoClips->integer);

    if (mcNumGiven) {
        mcNumClips = 0;
        for (i = 0; i < mcNumGiven; i++) {
            if (CL_MenuDemoUsable(mcGiven[i].time, mcGiven[i].victim, length)) {
                mcClips[mcNumClips].time = mcGiven[i].time;
                mcClips[mcNumClips].victim = mcGiven[i].victim;
                mcClips[mcNumClips].mod = mcGiven[i].mod;
                mcNumClips++;
            }
        }
        qsort(mcClips, mcNumClips, sizeof(mcClips[0]), CL_MenuDemoByClipTime);
        return;
    }
    Cvar_VariableStringBuffer("cl_demoFragInfo", info, sizeof(info));
    count = CL_MenuDemoParse(info, frags, MD_MAX_FRAGS);
    for (i = 0; i < count; i++) {
        if (CL_MenuDemoUsable(frags[i].time, frags[i].victim, length)) {
            frags[n++] = frags[i];
        }
    }
    CL_MenuDemoScore(frags, n);
    mcNumClips = CL_MenuDemoPick(frags, n, mcClips, want);
}

static qboolean CL_MenuDemoMissileKill(int mod) {
    return mod == MD_MOD_ROCKET || mod == MD_MOD_ROCKET_SPLASH || mod == MD_MOD_GRENADE || mod == MD_MOD_GRENADE_SPLASH ||
           mod == MD_MOD_PLASMA || mod == MD_MOD_PLASMA_SPLASH || mod == MD_MOD_BFG;
}

// one camera of the director over [a, b] seconds of the demo
static void CL_MenuDemoCamera(int type, float a, float b, const mdFrag_t* f) {
    float yaw = CL_MenuDemoRandom(0.0f, 360.0f), sweep = CL_MenuDemoRandom(35.0f, 90.0f) * ((rand() & 1) ? 1.0f : -1.0f);
    int v = f->victim;

    switch (type) {
        case CAM_ORBIT:
            Cbuf_AddText(va("dc orbit %.3f %.3f pov~%d %.0f %.0f %.0f %.0f %.0f\n", a, b, v, CL_MenuDemoRandom(130.0f, 230.0f),
                            CL_MenuDemoRandom(20.0f, 110.0f), yaw, yaw + sweep, CL_MenuDemoRandom(70.0f, 95.0f)));
            break;
        case CAM_CHASE:
            Cbuf_AddText(va("dc chase %.3f %.3f pov %.0f %.0f %.0f %.0f\n", a, b, CL_MenuDemoRandom(80.0f, 130.0f),
                            CL_MenuDemoRandom(25.0f, 55.0f), CL_MenuDemoRandom(-35.0f, 35.0f), CL_MenuDemoRandom(85.0f, 105.0f)));
            break;
        case CAM_VICTIM_EYE:
            Cbuf_AddText(va("dc eye %.3f %.3f %d %.0f\n", a, b, v, CL_MenuDemoRandom(90.0f, 110.0f)));
            break;
        case CAM_FIRST_PERSON:
            Cbuf_AddText(va("dc fp %.3f %.3f\n", a, b));
            if (rand() & 1) {
                Cbuf_AddText(va("dc zoom %.3f %.3f 105 %.0f smooth\n", a, b, CL_MenuDemoRandom(60.0f, 85.0f)));
            }
            break;
        case CAM_FOLLOW: {
            float r = CL_MenuDemoRandom(110.0f, 180.0f), rad = DEG2RAD(yaw);

            Cbuf_AddText(va("dc follow %.3f %.3f %d %.0f,%.0f,%.0f %.0f,%.0f,%.0f %.0f smooth\n", a, b, v, cos(rad) * r, sin(rad) * r,
                            CL_MenuDemoRandom(20.0f, 90.0f), cos(rad + DEG2RAD(sweep)) * r, sin(rad + DEG2RAD(sweep)) * r,
                            CL_MenuDemoRandom(20.0f, 90.0f), CL_MenuDemoRandom(70.0f, 90.0f)));
            Cbuf_AddText(va("dc look %.3f %.3f pov~%d~0.7\n", a, b, v));
            break;
        }
        case CAM_VERTIGO:
            Cbuf_AddText(va("dc vertigo %.3f %.3f %d %.0f %.0f %.0f %.0f %.0f smooth\n", a, b, v, CL_MenuDemoRandom(220.0f, 300.0f),
                            CL_MenuDemoRandom(90.0f, 130.0f), CL_MenuDemoRandom(35.0f, 50.0f), yaw, CL_MenuDemoRandom(5.0f, 25.0f)));
            break;
        case CAM_MISSILE:
            // from just behind it and a little above (at its very point the camera is inside the missile's own model), and
            // behind the one who fires it until it is in the air
            Cbuf_AddText(va("dc chase %.3f %.3f spov %.0f %.0f %.0f %.0f\n", a, b, CL_MenuDemoRandom(60.0f, 85.0f),
                            CL_MenuDemoRandom(10.0f, 20.0f), CL_MenuDemoRandom(-10.0f, 10.0f), CL_MenuDemoRandom(95.0f, 110.0f)));
            break;
        case CAM_SPIN:
            Cbuf_AddText(va("dc spin %.3f %.3f pov~%d line %.0f %.0f %.0f %.0f\n", a, b, v, CL_MenuDemoRandom(120.0f, 190.0f), yaw,
                            yaw + sweep * 1.5f, CL_MenuDemoRandom(75.0f, 95.0f)));
            break;
        case CAM_RIDE:
            Cbuf_AddText(va("dc ride %.3f %.3f pov %.0f %.0f %.0f %.0f\n", a, b, CL_MenuDemoRandom(-70.0f, -40.0f),
                            CL_MenuDemoRandom(5.0f, 30.0f), CL_MenuDemoRandom(35.0f, 60.0f) * ((rand() & 1) ? 1.0f : -1.0f),
                            CL_MenuDemoRandom(85.0f, 100.0f)));
            Cbuf_AddText(va("dc look %.3f %.3f %d 0.8\n", a, b, v));
            break;
    }
    // now and then a tilt, or a hand holding it
    if (type != CAM_FIRST_PERSON && type != CAM_VICTIM_EYE && type != CAM_MISSILE) {
        int extra = rand() % 6;

        if (extra == 0) {
            float roll = CL_MenuDemoRandom(4.0f, 10.0f) * ((rand() & 1) ? 1.0f : -1.0f);
            Cbuf_AddText(va("dc roll %.3f %.3f %.1f %.1f smooth\n", a, b, roll, -roll * 0.5f));
        } else if (extra == 1) {
            Cbuf_AddText(va("dc shake %.3f %.3f %.1f %.1f\n", a, b, CL_MenuDemoRandom(0.4f, 1.0f), CL_MenuDemoRandom(1.5f, 3.0f)));
        }
    }
}

// the next camera of the clip, or the next clip, or the end
static void CL_MenuDemoCue(void) {
    const mdFrag_t* f;
    int cams = Com_Clamp(1, 12, cl_menuDemoCams->integer), type, tries;
    float camTime = Com_Clamp(1.0f, 30.0f, cl_menuDemoCamTime->value);
    float speed, len, a, b;
    qboolean seek;

    if (mcCam >= cams) {
        mcCam = 0;
        mcUsed = 0;
        mcClip++;
    }
    if (mcClip >= mcNumClips) {
        CL_MenuDemoChildDone();
        return;
    }
    f = &mcClips[mcClip];

    speed = Com_Clamp(0.005f, 1.0f, cl_menuDemoSpeed->value * CL_MenuDemoRandom(0.6f, 1.6f));
    len = camTime * speed;
    if (cl_menuDemoReplay->integer) {
        // every camera has the frag in it, late in its time
        a = f->time * 0.001f - len * CL_MenuDemoRandom(0.5f, 0.7f);
        seek = qtrue;
    } else if (mcCam == 0) {
        // the cameras follow one another through the frag, which falls in the middle one
        a = f->time * 0.001f - camTime * cl_menuDemoSpeed->value * (cams * 0.5f + 0.1f);
        seek = qtrue;
    } else {
        a = mcT1 * 0.001f;
        seek = qfalse;
    }
    a = MAX(a, 0.5f);
    b = a + len;

    for (tries = 0;; tries++) {
        type = rand() % CAM_COUNT;
        if (type == CAM_MISSILE && (!CL_MenuDemoMissileKill(f->mod) || !cl_menuDemoReplay->integer)) {
            continue;
        }
        if (!(mcUsed & (1 << type)) || tries > 40) {
            break;
        }
    }
    if (cl_menuDemoCam->integer >= 0 && cl_menuDemoCam->integer < CAM_COUNT) {
        type = cl_menuDemoCam->integer;
    }
    mcUsed |= 1 << type;
    if (type == CAM_MISSILE) {
        // the missile's flight is short and ends at the frag: slower, and no further (after it there is no missile to ride,
        // only the wall it went into)
        speed = MIN(speed, 0.1f);
        len = camTime * speed;
        b = f->time * 0.001f;
        a = MAX(b - len, 0.5f);
    }

    Cbuf_AddText("dc clear\n");
    CL_MenuDemoCamera(type, a - 0.25f, b + 0.5f, f);
    Cvar_Set("timescale", va("%.6f", speed));
    mcT0 = (int)(a * 1000.0f);
    mcT1 = (int)(b * 1000.0f);
    mcCam++;
    mcSpeed = speed;
    mcEaseOut = cl_menuDemoReplay->integer || mcCam >= cams;
    mcEaseStart = -1;
    mcSince = Sys_Milliseconds();
    mcFrames = 0;
    if (seek) {
        Cbuf_AddText(va("seekdemo %.3f\n", a));
        mcState = MC_SEEK;
        CL_DemoWindowBackdropReport(MD_PLAYING, qfalse);
    } else {
        mcState = MC_PLAY;
        CL_DemoWindowBackdropReport(MD_PLAYING, qtrue);
    }
}

void CL_MenuDemoChildFrame(void) {
    int now = Sys_Milliseconds(), pos;

    switch (mcState) {
        case MC_IDLE:
        case MC_DONE:
            return;
        case MC_WAIT:
            if (clc.state != CA_ACTIVE || !clc.demoplaying || !cgvm) {
                // (it is at CA_DISCONNECTED before the demo command runs, and again if the demo is no good)
                if ((clc.state == CA_DISCONNECTED && now - mcSince > 3000) || now - mcSince > 60000) {
                    CL_MenuDemoChildDone();
                }
                return;
            }
            if (++mcFrames < 4) {
                return;
            }
            Cvar_Set("cg_drawDemoHUD", "0");
            // the cameras are random: the director keeps them clear of the walls (here only, not for everybody's dc)
            Cvar_Set("cg_directorCollide", "1");
            CL_MenuDemoPlan();
            mcClip = mcCam = mcUsed = 0;
            CL_MenuDemoCue();
            return;
        case MC_SEEK:
        case MC_PLAY:
            if (clc.state != CA_ACTIVE || !clc.demoplaying) {
                CL_MenuDemoChildDone();
                return;
            }
            break;
    }

    pos = Cvar_VariableIntegerValue("cl_demoPos");
    if (mcState == MC_SEEK) {
        if (!CL_DemoFastSeeking() && !CL_DemoPrewarmSimulating() && pos >= mcT0 - 150 && pos < mcT1) {
            if (++mcFrames >= 3) {
                mcState = MC_PLAY;
                CL_DemoWindowBackdropReport(MD_PLAYING, qtrue);
            }
        } else if (now - mcSince > 15000) {
            // it does not get there: on to the next clip
            mcCam = 999;
            CL_MenuDemoCue();
        }
        return;
    }
    if (pos < mcT0 - 1000) {
        CL_MenuDemoCue();
        return;
    }

    // The curve averages half speed, so start with half a ramp's worth of
    // demo time left. Finish on the wall clock even at the lowest timescale.
    if (mcEaseOut && mcEaseStart < 0 && pos < mcT1 &&
        mcT1 - pos - CL_DemoTimeFraction() <= mcSpeed * MD_EASE_OUT * 0.5f) {
        mcEaseStart = now;
    }
    if (mcEaseStart >= 0) {
        float progress = (float)(now - mcEaseStart) / MD_EASE_OUT;

        if (progress < 1.0f) {
            float left = 1.0f - progress;
            float speed = mcSpeed * left * left * (1.0f + 2.0f * progress);

            // A zero timescale would bypass the demo's fractional clock.
            Cvar_Set("timescale", va("%.6f", MAX(speed, 0.000001f)));
            return;
        }
        CL_MenuDemoCue();
    } else if (pos >= mcT1) {
        CL_MenuDemoCue();
    }
}

void CL_MenuDemoInit(void) {
    cl_menuDemo = Cvar_Get("cl_menuDemo", "1", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemo, "Behind the main menu, your own frags in slow motion from the recent demos");
    cl_menuDemoSpeed = Cvar_Get("cl_menuDemoSpeed", "0.01", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoSpeed, "How slow the menu's frags play, around this (each camera its own)");
    cl_menuDemoReplay = Cvar_Get("cl_menuDemoReplay", "1", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoReplay, "1: every camera shows the frag again; 0: the cameras follow one another through it");
    cl_menuDemoCamTime = Cvar_Get("cl_menuDemoCamTime", "5", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoCamTime, "Seconds each camera of the menu's frags stays");
    cl_menuDemoCams = Cvar_Get("cl_menuDemoCams", "5", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoCams, "Cameras each of the menu's frags gets before the next one");
    cl_menuDemoCam = Cvar_Get("cl_menuDemoCam", "-1", 0);
    Cvar_SetDescription(cl_menuDemoCam, "For trying the menu's cameras: -1 any of them, 0 to 8 always that one (orbit, chase, the "
                                        "victim's eyes, first person, follow, vertigo, the missile, spin, ride)");
    cl_menuDemoClips = Cvar_Get("cl_menuDemoClips", "3", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoClips, "Frags the menu shows of one demo before it goes on to another, 1 to 8");
    cl_menuDemoIndex = Cvar_Get("cl_menuDemoIndex", "1", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoIndex, "1: the menu keeps an index of the frags of the recent demos (" MD_INDEX_FILE
                                          ") and shows the best of them; 0: a recent demo at a time, whatever it has");
    Cvar_SetDescription(Cvar_Get("ui_menuDemoDim", "0.35", CVAR_ARCHIVE), "How much the menu darkens the frags behind it, 0 to 0.95");
    Cvar_Get("cl_menuDemoFade", "0", CVAR_ROM);
    Cvar_Get("cl_menuDemoLabel", "", CVAR_ROM);
    srand((unsigned)Sys_Milliseconds() ^ (unsigned)time(NULL));
}
