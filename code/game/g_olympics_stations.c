// Olympics stations: where an event takes place on a given map, placed by an
// admin from inside the game and kept in olympics/maps/<map>.json.
//
// A station has two points, each a position plus the direction of travel
// (the yaw the admin was facing): "start" and a second point whose meaning
// depends on the event (the long jump foul line, the strafe gate, the
// time trial finish). Lines are drawn across a point's direction of travel
// and are 2 * width units wide.

#include "g_local.h"
#include "g_json.h"
#include "g_olympics.h"
#include "g_olympics_json.h"

#define OLYS_MAX_STATIONS 16
#define OLYS_FILE_MAX     16384
#define OLYS_DEFAULT_WIDTH 128.0f

static olyStation_t olyStations[OLYS_MAX_STATIONS];
static int olyNumStations;
static qboolean olyStationsDirty;

static const char *OLYS_Path(void) {
    static char path[MAX_QPATH + 32];
    char mapname[MAX_QPATH];

    trap_Cvar_VariableStringBuffer("mapname", mapname, sizeof(mapname));
    Q_strlwr(mapname);
    Com_sprintf(path, sizeof(path), "olympics/maps/%s.json", mapname);
    return path;
}

static void OLYS_ReadPoint(int obj, const char *key, olyPoint_t *pt) {
    int n = OJ_Get(obj, key);

    Com_Memset(pt, 0, sizeof(*pt));
    if (n < 0 || ojNodes[n].type != OJ_OBJECT) {
        return;
    }
    pt->origin[0] = OJ_Float(n, "x", 0);
    pt->origin[1] = OJ_Float(n, "y", 0);
    pt->origin[2] = OJ_Float(n, "z", 0);
    pt->yaw = OJ_Float(n, "yaw", 0);
    pt->set = qtrue;
}

void OLYS_Load(void) {
    static char text[OLYS_FILE_MAX + 1];
    const char *path = OLYS_Path();
    fileHandle_t f;
    int len, root, list, c;

    olyNumStations = 0;
    olyStationsDirty = qfalse;
    len = trap_FS_FOpenFile(path, &f, FS_READ);
    if (!f) {
        return;
    }
    if (len <= 0 || len > OLYS_FILE_MAX) {
        G_Printf("olympics: %s has a bad size, stations ignored\n", path);
        trap_FS_FCloseFile(f);
        return;
    }
    trap_FS_Read(text, len, f);
    trap_FS_FCloseFile(f);
    text[len] = '\0';

    root = OJ_Parse(text);
    list = OJ_Get(root, "stations");
    if (list < 0 || ojNodes[list].type != OJ_OBJECT) {
        G_Printf("olympics: could not parse %s, stations ignored\n", path);
        return;
    }
    for (c = ojNodes[list].child; c >= 0 && olyNumStations < OLYS_MAX_STATIONS; c = ojNodes[c].next) {
        olyStation_t *st;

        if (!ojNodes[c].key || ojNodes[c].type != OJ_OBJECT) {
            continue;
        }
        st = &olyStations[olyNumStations++];
        Com_Memset(st, 0, sizeof(*st));
        Q_strncpyz(st->event, ojNodes[c].key, sizeof(st->event));
        OLYS_ReadPoint(c, "start", &st->start);
        OLYS_ReadPoint(c, "mark", &st->mark);
        st->width = OJ_Float(c, "width", OLYS_DEFAULT_WIDTH);
    }
    G_Printf("olympics: %d stations from %s\n", olyNumStations, path);
}

static jnode_t *OLYS_WritePoint(const olyPoint_t *pt) {
    jnode_t *o = J_Object();

    J_SetFloat(o, "x", pt->origin[0]);
    J_SetFloat(o, "y", pt->origin[1]);
    J_SetFloat(o, "z", pt->origin[2]);
    J_SetFloat(o, "yaw", pt->yaw);
    return o;
}

qboolean OLYS_Save(void) {
    static char out[OLYS_FILE_MAX];
    jnode_t *root, *list;
    fileHandle_t f;
    const char *path = OLYS_Path();
    int i;

    J_Reset();
    root = J_Object();
    list = J_Object();
    for (i = 0; i < olyNumStations; i++) {
        const olyStation_t *st = &olyStations[i];
        jnode_t *o = J_Object();

        if (st->start.set) {
            J_SetNode(o, "start", OLYS_WritePoint(&st->start));
        }
        if (st->mark.set) {
            J_SetNode(o, "mark", OLYS_WritePoint(&st->mark));
        }
        J_SetFloat(o, "width", st->width);
        J_SetNode(list, st->event, o);
    }
    J_SetNode(root, "stations", list);
    if (!J_Write(root, out, sizeof(out))) {
        return qfalse;
    }
    trap_FS_FOpenFile(path, &f, FS_WRITE);
    if (!f) {
        return qfalse;
    }
    trap_FS_Write(out, (int)strlen(out), f);
    trap_FS_FCloseFile(f);
    olyStationsDirty = qfalse;
    G_Printf("olympics: saved %d stations to %s\n", olyNumStations, path);
    return qtrue;
}

olyStation_t *OLYS_Edit(const char *event, qboolean create) {
    int i;

    for (i = 0; i < olyNumStations; i++) {
        if (!Q_stricmp(olyStations[i].event, event)) {
            if (create) {
                olyStationsDirty = qtrue;
            }
            return &olyStations[i];
        }
    }
    if (!create || olyNumStations >= OLYS_MAX_STATIONS) {
        return NULL;
    }
    i = olyNumStations++;
    Com_Memset(&olyStations[i], 0, sizeof(olyStations[i]));
    Q_strncpyz(olyStations[i].event, event, sizeof(olyStations[i].event));
    olyStations[i].width = OLYS_DEFAULT_WIDTH;
    olyStationsDirty = qtrue;
    return &olyStations[i];
}

const olyStation_t *OLYS_Get(const char *event) {
    const olyStation_t *st = OLYS_Edit(event, qfalse);

    return (st && st->start.set && st->mark.set) ? st : NULL;
}

qboolean OLYS_Remove(const char *event) {
    int i;

    for (i = 0; i < olyNumStations; i++) {
        if (!Q_stricmp(olyStations[i].event, event)) {
            memmove(&olyStations[i], &olyStations[i + 1], (olyNumStations - i - 1) * sizeof(olyStation_t));
            olyNumStations--;
            olyStationsDirty = qtrue;
            return qtrue;
        }
    }
    return qfalse;
}

int OLYS_Count(void) {
    return olyNumStations;
}

const olyStation_t *OLYS_At(int index) {
    return (index >= 0 && index < olyNumStations) ? &olyStations[index] : NULL;
}

qboolean OLYS_Dirty(void) {
    return olyStationsDirty;
}

// Id of a station's geometry: moving a station starts new records.
void OLYS_Hash(const olyStation_t *st, char *out, int size) {
    char buf[256];
    const char *text = buf;
    unsigned int h = 2166136261u;

    Com_sprintf(buf, sizeof(buf), "%.0f %.0f %.0f %.0f|%.0f %.0f %.0f %.0f|%.0f", st->start.origin[0],
                st->start.origin[1], st->start.origin[2], st->start.yaw, st->mark.origin[0], st->mark.origin[1],
                st->mark.origin[2], st->mark.yaw, st->width);

    for (; *text; text++) {
        h = (h ^ (unsigned char)*text) * 16777619u;
    }
    Com_sprintf(out, size, "%08x", h);
}
