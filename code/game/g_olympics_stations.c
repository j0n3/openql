// Olympics stations: where an event takes place on a given map, placed by an
// admin from inside the game and kept in olympics/maps/<map>.json.
//
// A station has two points, each a position plus the direction of travel
// (the yaw the admin was facing): "start" and a second point whose meaning
// depends on the event (the long jump foul line, the strafe gate, the
// time trial finish). Lines are drawn across a point's direction of travel
// and are 2 * width units wide.
//
// O-28: a station may also list gates (a course between start and mark, in
// order), targets to shoot, and spawn points for its event's rounds:
//   "gates":   [{"x", "y", "z", "yaw", "width", "height"}, ...]
//   "targets": [{"x", "y", "z", "shape": "sphere"|"box", "size", "delay", "up",
//                "path": [[x, y, z], ...], "speed", "launch": [vx, vy, vz],
//                "model"}, ...]
//   "spawns":  [{"x", "y", "z", "yaw"}, ...]
//   "path":    [[x, y, z], ...]   (O-57: a line for the bot pilots to follow)
// Gates and targets are part of the station's id (records), spawns and the
// path are not.

#include "g_local.h"
#include "g_json.h"
#include "g_olympics.h"
#include "g_olympics_json.h"

#define OLYS_MAX_STATIONS 48
#define OLYS_FILE_MAX     262144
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

static void OLYS_ReadSeries(int obj, olyStation_t *st) {
    int list = OJ_Get(obj, "series");
    int s, p, c;

    st->numSeries = 0;
    if (list < 0 || ojNodes[list].type != OJ_ARRAY) {
        return;
    }
    for (s = ojNodes[list].child; s >= 0 && st->numSeries < OLYS_MAX_SERIES; s = ojNodes[s].next) {
        olySeries_t *se = &st->series[st->numSeries];
        int plats = OJ_Get(s, "plats");

        if (ojNodes[s].type != OJ_OBJECT || plats < 0 || ojNodes[plats].type != OJ_ARRAY) {
            continue;
        }
        Com_Memset(se, 0, sizeof(*se));
        Q_strncpyz(se->name, OJ_Str(s, "name", ""), sizeof(se->name));
        OLYS_ReadPoint(s, "start", &se->start);
        for (p = ojNodes[plats].child; p >= 0 && se->numPlats < OLYS_MAX_PLATS; p = ojNodes[p].next) {
            float v[6];
            int n = 0;

            if (ojNodes[p].type != OJ_ARRAY) {
                continue;
            }
            for (c = ojNodes[p].child; c >= 0 && n < 6; c = ojNodes[c].next) {
                v[n++] = ojNodes[c].type == OJ_NUMBER ? (float)ojNodes[c].num : 0;
            }
            if (n == 6) {
                VectorSet(se->mins[se->numPlats], v[0], v[1], v[2]);
                VectorSet(se->maxs[se->numPlats], v[3], v[4], v[5]);
                se->numPlats++;
            }
        }
        if (se->start.set && se->numPlats) {
            st->numSeries++;
        }
    }
}

static int OLYS_ReadVec(int node, float *v) {
    int c, n = 0;

    if (node < 0 || ojNodes[node].type != OJ_ARRAY) {
        return 0;
    }
    for (c = ojNodes[node].child; c >= 0 && n < 3; c = ojNodes[c].next) {
        v[n++] = ojNodes[c].type == OJ_NUMBER ? (float)ojNodes[c].num : 0;
    }
    return n;
}

static void OLYS_ReadGates(int obj, olyStation_t *st) {
    int list = OJ_Get(obj, "gates");
    int g;

    st->numGates = 0;
    if (list < 0 || ojNodes[list].type != OJ_ARRAY) {
        return;
    }
    for (g = ojNodes[list].child; g >= 0 && st->numGates < OLYS_MAX_GATES; g = ojNodes[g].next) {
        olyGate_t *gate = &st->gates[st->numGates];

        if (ojNodes[g].type != OJ_OBJECT) {
            continue;
        }
        gate->origin[0] = OJ_Float(g, "x", 0);
        gate->origin[1] = OJ_Float(g, "y", 0);
        gate->origin[2] = OJ_Float(g, "z", 0);
        gate->yaw = OJ_Float(g, "yaw", 0);
        gate->width = OJ_Float(g, "width", OLYS_DEFAULT_WIDTH);
        gate->height = OJ_Float(g, "height", OLY_GATE_HEIGHT);
        if (gate->width > 0) {
            st->numGates++;
        }
    }
}

static void OLYS_ReadTargets(int obj, olyStation_t *st) {
    int list = OJ_Get(obj, "targets");
    int t;

    st->numTargets = 0;
    if (list < 0 || ojNodes[list].type != OJ_ARRAY) {
        return;
    }
    for (t = ojNodes[list].child; t >= 0 && st->numTargets < OLYS_MAX_TARGETS; t = ojNodes[t].next) {
        olyTargetDef_t *td = &st->targets[st->numTargets];
        int path, c;

        if (ojNodes[t].type != OJ_OBJECT) {
            continue;
        }
        Com_Memset(td, 0, sizeof(*td));
        td->origin[0] = OJ_Float(t, "x", 0);
        td->origin[1] = OJ_Float(t, "y", 0);
        td->origin[2] = OJ_Float(t, "z", 0);
        td->shape = !Q_stricmp(OJ_Str(t, "shape", "sphere"), "box") ? OLY_SHAPE_BOX : OLY_SHAPE_SPHERE;
        td->size = OJ_Float(t, "size", 16);
        td->delay = OJ_Int(t, "delay", 0);
        td->up = OJ_Int(t, "up", 0);
        td->speed = OJ_Float(t, "speed", 0);
        path = OJ_Get(t, "path");
        if (path >= 0 && ojNodes[path].type == OJ_ARRAY) {
            for (c = ojNodes[path].child; c >= 0 && td->numPath < OLY_TARGET_MAX_PATH; c = ojNodes[c].next) {
                if (OLYS_ReadVec(c, td->path[td->numPath]) == 3) {
                    td->numPath++;
                }
            }
        }
        td->launched = OLYS_ReadVec(OJ_Get(t, "launch"), td->launch) == 3;
        Q_strncpyz(td->model, OJ_Str(t, "model", ""), sizeof(td->model));
        if (td->size > 0) {
            st->numTargets++;
        }
    }
}

static void OLYS_ReadSpawns(int obj, olyStation_t *st) {
    int list = OJ_Get(obj, "spawns");
    int c;

    st->numSpawns = 0;
    if (list < 0 || ojNodes[list].type != OJ_ARRAY) {
        return;
    }
    for (c = ojNodes[list].child; c >= 0 && st->numSpawns < OLYS_MAX_SPAWNS; c = ojNodes[c].next) {
        olyPoint_t *sp = &st->spawns[st->numSpawns];

        if (ojNodes[c].type != OJ_OBJECT) {
            continue;
        }
        sp->origin[0] = OJ_Float(c, "x", 0);
        sp->origin[1] = OJ_Float(c, "y", 0);
        sp->origin[2] = OJ_Float(c, "z", 0);
        sp->yaw = OJ_Float(c, "yaw", 0);
        sp->set = qtrue;
        st->numSpawns++;
    }
}

// O-57: the path, standing points in order along the course.
static void OLYS_ReadPath(int obj, olyStation_t *st) {
    int list = OJ_Get(obj, "path");
    int c;

    st->numPath = 0;
    if (list < 0 || ojNodes[list].type != OJ_ARRAY) {
        return;
    }
    for (c = ojNodes[list].child; c >= 0 && st->numPath < OLYS_MAX_PATH; c = ojNodes[c].next) {
        if (OLYS_ReadVec(c, st->path[st->numPath]) == 3) {
            st->numPath++;
        }
    }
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
        // the mode still runs, but only events that need no station
        G_Printf("olympics: no station file %s, 0 stations\n", path);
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
        st->back = OJ_Float(c, "back", 0);
        OLYS_ReadSeries(c, st);
        OLYS_ReadGates(c, st);
        OLYS_ReadTargets(c, st);
        OLYS_ReadSpawns(c, st);
        OLYS_ReadPath(c, st);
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
        if (st->back > 0) {
            J_SetFloat(o, "back", st->back);
        }
        if (st->numSeries) {
            jnode_t *series = J_Array();
            int s, p, k;

            for (s = 0; s < st->numSeries; s++) {
                const olySeries_t *se = &st->series[s];
                jnode_t *so = J_Object(), *plats = J_Array();

                if (se->name[0]) {
                    J_SetString(so, "name", se->name);
                }
                J_SetNode(so, "start", OLYS_WritePoint(&se->start));
                for (p = 0; p < se->numPlats; p++) {
                    jnode_t *box = J_Array();

                    for (k = 0; k < 3; k++) {
                        J_PushInt(box, (int)se->mins[p][k]);
                    }
                    for (k = 0; k < 3; k++) {
                        J_PushInt(box, (int)se->maxs[p][k]);
                    }
                    J_Push(plats, box);
                }
                J_SetNode(so, "plats", plats);
                J_Push(series, so);
            }
            J_SetNode(o, "series", series);
        }
        if (st->numGates) {
            jnode_t *gates = J_Array();
            int g;

            for (g = 0; g < st->numGates; g++) {
                jnode_t *go = J_Object();

                J_SetFloat(go, "x", st->gates[g].origin[0]);
                J_SetFloat(go, "y", st->gates[g].origin[1]);
                J_SetFloat(go, "z", st->gates[g].origin[2]);
                J_SetFloat(go, "yaw", st->gates[g].yaw);
                J_SetFloat(go, "width", st->gates[g].width);
                J_SetFloat(go, "height", st->gates[g].height);
                J_Push(gates, go);
            }
            J_SetNode(o, "gates", gates);
        }
        if (st->numTargets) {
            jnode_t *targets = J_Array();
            int t, k, c;

            for (t = 0; t < st->numTargets; t++) {
                const olyTargetDef_t *td = &st->targets[t];
                jnode_t *to = J_Object();

                J_SetFloat(to, "x", td->origin[0]);
                J_SetFloat(to, "y", td->origin[1]);
                J_SetFloat(to, "z", td->origin[2]);
                J_SetString(to, "shape", td->shape == OLY_SHAPE_BOX ? "box" : "sphere");
                J_SetFloat(to, "size", td->size);
                J_SetInt(to, "delay", td->delay);
                J_SetInt(to, "up", td->up);
                if (td->numPath) {
                    jnode_t *path = J_Array();

                    for (k = 0; k < td->numPath; k++) {
                        jnode_t *v = J_Array();

                        for (c = 0; c < 3; c++) {
                            J_PushInt(v, (int)td->path[k][c]);
                        }
                        J_Push(path, v);
                    }
                    J_SetNode(to, "path", path);
                    J_SetFloat(to, "speed", td->speed);
                }
                if (td->launched) {
                    jnode_t *v = J_Array();

                    for (c = 0; c < 3; c++) {
                        J_PushInt(v, (int)td->launch[c]);
                    }
                    J_SetNode(to, "launch", v);
                }
                if (td->model[0]) {
                    J_SetString(to, "model", td->model);
                }
                J_Push(targets, to);
            }
            J_SetNode(o, "targets", targets);
        }
        if (st->numSpawns) {
            jnode_t *spawns = J_Array();
            int k;

            for (k = 0; k < st->numSpawns; k++) {
                J_Push(spawns, OLYS_WritePoint(&st->spawns[k]));
            }
            J_SetNode(o, "spawns", spawns);
        }
        if (st->numPath) {
            jnode_t *path = J_Array();
            int k, c;

            for (k = 0; k < st->numPath; k++) {
                jnode_t *pt = J_Array();

                for (c = 0; c < 3; c++) {
                    J_PushInt(pt, (int)st->path[k][c]);
                }
                J_Push(path, pt);
            }
            J_SetNode(o, "path", path);
        }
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

    return (st && st->start.set) ? st : NULL;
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

    int s, p, k;

    if (st->back > 0) {
        // stations from before O-24 have none: their hash stays the same
        Q_strcat(buf, sizeof(buf), va("|%.0f", st->back));
    }
    for (; *text; text++) {
        h = (h ^ (unsigned char)*text) * 16777619u;
    }
    for (s = 0; s < st->numSeries; s++) {
        const olyPoint_t *sp = &st->series[s].start;

        h = (h ^ (unsigned int)(int)sp->origin[0]) * 16777619u;
        h = (h ^ (unsigned int)(int)sp->origin[1]) * 16777619u;
        h = (h ^ (unsigned int)(int)sp->origin[2]) * 16777619u;
        h = (h ^ (unsigned int)(int)sp->yaw) * 16777619u;
        for (p = 0; p < st->series[s].numPlats; p++) {
            for (k = 0; k < 3; k++) {
                h = (h ^ (unsigned int)(int)st->series[s].mins[p][k]) * 16777619u;
                h = (h ^ (unsigned int)(int)st->series[s].maxs[p][k]) * 16777619u;
            }
        }
    }
    // O-28: gates and targets change the course; stations without them keep their id
    for (s = 0; s < st->numGates; s++) {
        const olyGate_t *g = &st->gates[s];

        h = (h ^ (unsigned int)(int)g->origin[0]) * 16777619u;
        h = (h ^ (unsigned int)(int)g->origin[1]) * 16777619u;
        h = (h ^ (unsigned int)(int)g->origin[2]) * 16777619u;
        h = (h ^ (unsigned int)(int)g->yaw) * 16777619u;
        h = (h ^ (unsigned int)(int)g->width) * 16777619u;
        h = (h ^ (unsigned int)(int)g->height) * 16777619u;
    }
    for (s = 0; s < st->numTargets; s++) {
        const olyTargetDef_t *td = &st->targets[s];
        float v[8];

        v[0] = td->origin[0], v[1] = td->origin[1], v[2] = td->origin[2], v[3] = td->size;
        v[4] = (float)td->shape, v[5] = (float)td->delay, v[6] = (float)td->up, v[7] = td->speed;
        for (k = 0; k < 8; k++) {
            h = (h ^ (unsigned int)(int)v[k]) * 16777619u;
        }
        for (p = 0; p < td->numPath; p++) {
            for (k = 0; k < 3; k++) {
                h = (h ^ (unsigned int)(int)td->path[p][k]) * 16777619u;
            }
        }
        for (k = 0; td->launched && k < 3; k++) {
            h = (h ^ (unsigned int)(int)td->launch[k]) * 16777619u;
        }
    }
    Com_sprintf(out, size, "%08x", h);
}
