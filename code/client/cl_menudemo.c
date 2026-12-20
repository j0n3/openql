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

- in the game: which demos (the recent ones of the map that has the most of
  them), when the child runs and when it does not, the fade, the label;
- in the child: the frags of the demo it was given, and for each a handful of
  cameras of the director (cg_director.c), a new one every few seconds.
*/

#include "client.h"

enum { MD_LOADING, MD_PLAYING, MD_DONE };

#define MD_MAX_DEMOS 4096
#define MD_RECENT 48
#define MD_START_DELAY 1200   // of menu before the child is started
#define MD_HOLD 2500          // the last frame stays this long while the child seeks
#define MD_LOAD_TIMEOUT 45000
#define MD_MAX_MISSES 8       // demos in a row with nothing to show: no more of it this session

static cvar_t* cl_menuDemo;
static cvar_t* cl_menuDemoSpeed;
static cvar_t* cl_menuDemoReplay;
static cvar_t* cl_menuDemoCamTime;
static cvar_t* cl_menuDemoCams;
static cvar_t* cl_menuDemoClips;

/*
=============================================================================
in the game
=============================================================================
*/

typedef struct {
    char name[MAX_QPATH];
    char map[MAX_QPATH];
    int time;
} mdDemo_t;

static mdDemo_t mdQueue[MD_RECENT];
static int mdQueued, mdNext;
static qboolean mdListed;
static int mdSince, mdAsked, mdLastLive, mdLastFrame;
static int mdMisses;
static qboolean mdGaveUp, mdWasLive;
static float mdFade;
static int mdCurrent = -1;

static int CL_MenuDemoByTime(const void* a, const void* b) {
    return ((const mdDemo_t*)b)->time - ((const mdDemo_t*)a)->time;
}

// the recent demos of the map that has the most of them, in any order
static void CL_MenuDemoList(void) {
    static mdDemo_t recent[MD_RECENT];
    char ext[16], info[MAX_INFO_STRING];
    char** files;
    int count, i, j, n = 0, best = -1, bestCount = 0;
    mdDemo_t* all;

    mdListed = qtrue;
    mdQueued = mdNext = 0;
    Com_sprintf(ext, sizeof(ext), ".%s%d", DEMOEXT, PROTOCOL_VERSION);
    files = FS_ListFiles("demos", ext, &count);
    if (!files) {
        return;
    }
    count = MIN(count, MD_MAX_DEMOS);
    all = Z_Malloc(MAX(count, 1) * sizeof(*all));
    for (i = 0; i < count; i++) {
        if (strlen(files[i]) >= sizeof(all[n].name) || strpbrk(files[i], "\";\r\n")) {
            continue;
        }
        Q_strncpyz(all[n].name, files[i], sizeof(all[n].name));
        all[n].time = FS_FileTime(va("demos/%s", files[i]));
        n++;
    }
    FS_FreeFileList(files);
    qsort(all, n, sizeof(*all), CL_MenuDemoByTime);
    n = MIN(n, MD_RECENT);
    for (i = 0; i < n; i++) {
        recent[i] = all[i];
        recent[i].map[0] = '\0';
        if (CL_DemoInfo(recent[i].name, info, sizeof(info))) {
            Q_strncpyz(recent[i].map, Info_ValueForKey(info, "map"), sizeof(recent[i].map));
        }
    }
    Z_Free(all);

    for (i = 0; i < n; i++) {
        int same = 0;

        if (!recent[i].map[0]) {
            continue;
        }
        for (j = 0; j < n; j++) {
            same += !Q_stricmp(recent[i].map, recent[j].map);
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
        if (!Q_stricmp(recent[i].map, recent[best].map)) {
            mdQueue[mdQueued++] = recent[i];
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

    if (mdCurrent < 0 || mdFade <= 0.0f) {
        Cvar_Set("cl_menuDemoLabel", "");
        return;
    }
    Q_strncpyz(name, mdQueue[mdCurrent].name, sizeof(name));
    ext = strrchr(name, '.');
    if (ext) {
        *ext = '\0';
    }
    date[0] = '\0';
    t = (time_t)mdQueue[mdCurrent].time;
    tm = t ? localtime(&t) : NULL;
    if (tm) {
        strftime(date, sizeof(date), "%d/%m/%Y", tm);
    }
    Cvar_Set("cl_menuDemoLabel", date[0] ? va("%s  ·  %s", name, date) : name);
}

static qboolean CL_MenuDemoPlayNext(void) {
    int tries;

    if (!mdListed || mdNext >= mdQueued) {
        CL_MenuDemoList();
    }
    for (tries = 0; tries < mdQueued && mdNext < mdQueued; tries++) {
        int i = mdNext++;

        if (CL_DemoWindowBackdropPlay(mdQueue[i].name)) {
            mdCurrent = i;
            mdAsked = Sys_Milliseconds();
            mdWasLive = qfalse;
            return qtrue;
        }
    }
    return qfalse;
}

static void CL_MenuDemoOff(void) {
    if (CL_DemoWindowBackdropRunning()) {
        CL_DemoWindowBackdropStop();
    }
    if (mdFade != 0.0f || mdCurrent >= 0) {
        mdFade = 0.0f;
        mdCurrent = -1;
        Cvar_Set("cl_menuDemoFade", "0");
        Cvar_Set("cl_menuDemoLabel", "");
    }
    mdSince = 0;
}

void CL_MenuDemoFrame(void) {
    int now = Sys_Milliseconds(), state, dt;
    qboolean live, show;

    if (com_demoWindowParent) {
        return;
    }
    if (!cl_menuDemo->integer || mdGaveUp || clc.state != CA_DISCONNECTED || !uivm || !(Key_GetCatcher() & KEYCATCH_UI) ||
        com_sv_running->integer || !cls.rendererStarted || CL_DemoWindowOpen() || com_minimized->integer) {
        CL_MenuDemoOff();
        if (!cl_menuDemo->integer) {
            mdGaveUp = qfalse;  // turning it on again is asking again
            mdMisses = 0;
        }
        return;
    }
    dt = mdLastFrame ? MIN(now - mdLastFrame, 200) : 0;
    mdLastFrame = now;
    if (!mdSince) {
        mdSince = now;
    }

    if (!CL_DemoWindowBackdropRunning()) {
        mdFade = 0.0f;
        Cvar_Set("cl_menuDemoFade", "0");
        if (now - mdSince >= MD_START_DELAY && !CL_MenuDemoPlayNext()) {
            mdSince = now + 5000;  // nothing to play, or the window is on its way out: later
            if (mdListed && !mdQueued) {
                mdGaveUp = qtrue;
            }
        }
        return;
    }

    state = CL_DemoWindowBackdropState();
    live = (state & 0x100) ? qtrue : qfalse;
    if (live) {
        mdLastLive = now;
        mdWasLive = qtrue;
        mdMisses = 0;
    }
    if ((state & 0xff) == MD_DONE || (!mdWasLive && now - mdAsked > MD_LOAD_TIMEOUT)) {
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

    show = live || (mdWasLive && now - mdLastLive < MD_HOLD);
    if (show) {
        mdFade = MIN(1.0f, mdFade + dt / 900.0f);
    } else {
        mdFade = MAX(0.0f, mdFade - dt / 500.0f);
    }
    Cvar_Set("cl_menuDemoFade", va("%.3f", mdFade));
    CL_MenuDemoLabel();
}

void CL_MenuDemoDraw(void) {
    if (com_demoWindowParent || mdFade <= 0.0f) {
        return;
    }
    if (!CL_DemoWindowBackdropDraw(1.0f)) {
        mdFade = 0.0f;
        Cvar_Set("cl_menuDemoFade", "0");
    }
}

/*
=============================================================================
in the child: the director
=============================================================================
*/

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

typedef struct {
    int time, victim, mod;
    float score;
} mdFrag_t;

typedef enum { MC_IDLE, MC_WAIT, MC_SEEK, MC_PLAY, MC_DONE } mdChild_t;
enum { CAM_ORBIT, CAM_CHASE, CAM_VICTIM_EYE, CAM_FIRST_PERSON, CAM_FOLLOW, CAM_VERTIGO, CAM_MISSILE, CAM_SPIN, CAM_RIDE, CAM_COUNT };

static mdChild_t mcState;
static int mcSince, mcFrames;
static mdFrag_t mcClips[8];
static int mcNumClips, mcClip, mcCam;
static int mcT0, mcT1;  // of the camera on screen, demo ms
static int mcUsed;      // camera types this clip has had

static float CL_MenuDemoRandom(float a, float b) {
    return a + (b - a) * (float)(rand() & 0x7fff) / 32767.0f;
}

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
    Cvar_Set("timescale", "1");
    CL_DemoWindowBackdropReport(MD_LOADING, qfalse);
}

static int CL_MenuDemoByScore(const void* a, const void* b) {
    float d = ((const mdFrag_t*)b)->score - ((const mdFrag_t*)a)->score;

    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static int CL_MenuDemoByClipTime(const void* a, const void* b) {
    return ((const mdFrag_t*)a)->time - ((const mdFrag_t*)b)->time;
}

// the frags worth showing: several in a row before one alone, the hard weapons before the easy ones, and some luck
static void CL_MenuDemoPlan(void) {
    static mdFrag_t frags[MD_MAX_FRAGS];
    char info[MAX_STRING_CHARS];
    const char* p;
    int n = 0, i, j, length = Cvar_VariableIntegerValue("cl_demoLength");
    int want = Com_Clamp(1, ARRAY_LEN(mcClips), cl_menuDemoClips->integer);

    Cvar_VariableStringBuffer("cl_demoFragInfo", info, sizeof(info));
    for (p = info; *p && n < MD_MAX_FRAGS;) {
        int t = 0, victim = -1, mod = 0;

        if (sscanf(p, "%d:%d:%d", &t, &victim, &mod) == 3 && victim >= 0 && victim < MAX_CLIENTS && t > 4000 && t < length - 3000) {
            frags[n].time = t;
            frags[n].victim = victim;
            frags[n].mod = mod;
            n++;
        }
        while (*p && *p != ' ') {
            p++;
        }
        while (*p == ' ') {
            p++;
        }
    }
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
    qsort(frags, n, sizeof(frags[0]), CL_MenuDemoByScore);
    // (not two of the same burst: the second would be the first again)
    mcNumClips = 0;
    for (i = 0; i < n && mcNumClips < want; i++) {
        for (j = 0; j < mcNumClips; j++) {
            if (abs(mcClips[j].time - frags[i].time) < 3000) {
                break;
            }
        }
        if (j == mcNumClips) {
            mcClips[mcNumClips++] = frags[i];
        }
    }
    qsort(mcClips, mcNumClips, sizeof(mcClips[0]), CL_MenuDemoByClipTime);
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
            Cbuf_AddText(va("dc eye %.3f %.3f mpov %.0f\n", a, b, CL_MenuDemoRandom(95.0f, 115.0f)));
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

    speed = Com_Clamp(0.05f, 1.0f, cl_menuDemoSpeed->value * CL_MenuDemoRandom(0.6f, 1.6f));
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
        if (type == CAM_MISSILE && (!CL_MenuDemoMissileKill(f->mod) || b * 1000.0f < f->time)) {
            continue;
        }
        if (!(mcUsed & (1 << type)) || tries > 40) {
            break;
        }
    }
    mcUsed |= 1 << type;

    Cbuf_AddText("dc clear\n");
    CL_MenuDemoCamera(type, a - 0.25f, b + 0.5f, f);
    Cvar_Set("timescale", va("%.3f", speed));
    mcT0 = (int)(a * 1000.0f);
    mcT1 = (int)(b * 1000.0f);
    mcCam++;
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
    if (pos >= mcT1 || pos < mcT0 - 1000) {
        CL_MenuDemoCue();
    }
}

void CL_MenuDemoInit(void) {
    cl_menuDemo = Cvar_Get("cl_menuDemo", "1", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemo, "Behind the main menu, your own frags in slow motion from the recent demos");
    cl_menuDemoSpeed = Cvar_Get("cl_menuDemoSpeed", "0.2", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoSpeed, "How slow the menu's frags play, around this (each camera its own)");
    cl_menuDemoReplay = Cvar_Get("cl_menuDemoReplay", "1", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoReplay, "1: every camera shows the frag again; 0: the cameras follow one another through it");
    cl_menuDemoCamTime = Cvar_Get("cl_menuDemoCamTime", "5", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoCamTime, "Seconds each camera of the menu's frags stays");
    cl_menuDemoCams = Cvar_Get("cl_menuDemoCams", "5", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoCams, "Cameras each of the menu's frags gets before the next one");
    cl_menuDemoClips = Cvar_Get("cl_menuDemoClips", "3", CVAR_ARCHIVE);
    Cvar_SetDescription(cl_menuDemoClips, "Frags the menu takes from a demo before the next demo");
    Cvar_SetDescription(Cvar_Get("ui_menuDemoDim", "0.45", CVAR_ARCHIVE), "How much the menu darkens the frags behind it, 0 to 0.95");
    Cvar_Get("cl_menuDemoFade", "0", CVAR_ROM);
    Cvar_Get("cl_menuDemoLabel", "", CVAR_ROM);
    srand((unsigned)Sys_Milliseconds() ^ (unsigned)time(NULL));
}
