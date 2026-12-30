// O-52: ghost replays. The server records a run sample by sample (where the
// player is, where they look, their animation, weapon, jumps and shots), keeps
// the record holder's run and a bot's demo run of every event key in a file
// (g_olympics_ghostfile.c), and plays one back during the event's intro and
// practice: a see-through player at the venue, running the run in a loop.
//
// The ghost is one entity, ET_PLAYER with the invisibility shell (see-through
// on any client), no client behind it: nothing to touch, hit or block, no
// gate, target or finish sees it (they look at clients), and it has no score.
// It takes its player model from a client in the game (a bot if there is one).
// CS_OLY_GHOST gives an OpenQL cgame its number and its label.
//
// Records never read a ghost: a ghost is written after a mark is judged, from
// what the server saw, and only played back.

#include "g_olympics_local.h"
#include "g_olympics_ghost.h"

vmCvar_t oly_ghost;

#define OLYG_REC_SLOTS     16     // runs recorded at once
#define OLYG_LEAD          10     // samples kept from standing at the start (0.5 s)
#define OLYG_HOLD          1500   // ms the ghost stands at the end of the run before it starts again
#define OLYG_TELEPORT_DIST 256.0f // a jump this long between two samples is a teleport

// A client's run being recorded.
typedef struct {
    qboolean on;
    int slot;                     // in olygRecBuf
    int count;
    int nextSample;               // level.time of the next sample
    int eventSeq;                 // the client's ps.eventSequence already looked at
    int numPending;               // events since the last sample
    unsigned char pending[OLYG_MAX_EVENTS], pendingParm[OLYG_MAX_EVENTS];
    qboolean overflow;            // longer than OLYG_MAX_MSEC: not kept
    char key[OLY_KEY_LEN];
} olygRec_t;

static olygRec_t olygRec[MAX_CLIENTS];
static olyGhostSample_t olygRecBuf[OLYG_REC_SLOTS][OLYG_MAX_SAMPLES];
static qboolean olygSlotUsed[OLYG_REC_SLOTS];

// The ghosts of one key, as on disk.
static struct {
    qboolean loaded;
    char key[OLY_KEY_LEN];
    qboolean haveRecord, haveBot;
    olyGhost_t record, bot;
} olygCache;

// What plays.
static struct {
    gentity_t *ent;
    olyGhost_t g;                 // a copy: a new file does not move the ghost mid-run
    qboolean have;
    qboolean dirty;               // a new run was saved: take it at the next loop
    char key[OLY_KEY_LEN];
    int start;                    // level.time the loop started
    int lastIndex;                // the last sample whose events were sent
    int modelClient;
    char label[96];
    const olyEvent_t *announced;  // the round whose chat line was sent (event and intro time)
    int announcedRound;
} olygPlay;

static int olygRound;             // changes at each intro (OLYG_Frame sees the phase go to intro)
static olyPhase_t olygLastPhase;
static const olyEvent_t *olygLastEvent;

static olyGhost_t olygTmp;
static unsigned char olygFileBuf[OLYG_FILE_MAX];
static char olygConfig[MAX_STRING_CHARS];

void OLYG_RegisterCvars(void) {
    // 0: no ghost; 1: in the intro and practice; 2: also in the competition, as a pacer
    trap_Cvar_Register(&oly_ghost, "oly_ghost", "1", CVAR_ARCHIVE);
}

// Events with a ghost: one player's run judged on its own, with records.
static qboolean OLYG_Ghostable(const olyEvent_t *ev) {
    return ev && !ev->noRecords && !ev->legs && ev->format != OLY_FMT_ELIM && !ev->phaseStart;
}

// A name for a file and a label: printable, none of the characters
// configstrings and the chat give a meaning.
static void OLYG_CleanText(const char *in, char *out, int size) {
    int n = 0;

    for (; *in && n < size - 1; in++) {
        unsigned char c = (unsigned char)*in;

        if (c < 0x20 || c >= 0x7f || c == '\\' || c == '"' || c == ';' || c == '%') {
            continue;
        }
        out[n++] = (char)c;
    }
    out[n] = '\0';
}

/*
==============================================================================
Files
==============================================================================
*/

// A ghost of the key from disk; qfalse when there is none, or it is refused.
static qboolean OLYG_Load(const char *key, int kind, olyGhost_t *g) {
    char path[MAX_QPATH];
    fileHandle_t f;
    const char *why;
    int len;

    OLYG_Path(key, kind, path, sizeof(path));
    len = trap_FS_FOpenFile(path, &f, FS_READ);
    if (!f) {
        return qfalse;
    }
    if (len <= 0) {
        trap_FS_FCloseFile(f);
        return qfalse;  // cleared (oly_ghost_clear)
    }
    if (len > OLYG_FILE_MAX) {
        trap_FS_FCloseFile(f);
        G_Printf("olympics: ghost %s refused: larger than %d bytes\n", path, OLYG_FILE_MAX);
        return qfalse;
    }
    trap_FS_Read(olygFileBuf, len, f);
    trap_FS_FCloseFile(f);
    why = OLYG_Decode(olygFileBuf, len, key, g);
    if (!why && g->kind != kind) {
        why = "another kind";
    }
    if (why) {
        G_Printf("olympics: ghost %s refused: %s\n", path, why);
        Com_Memset(g, 0, sizeof(*g));
        return qfalse;
    }
    return qtrue;
}

static void OLYG_CacheFor(const char *key) {
    if (olygCache.loaded && !strcmp(olygCache.key, key)) {
        return;
    }
    olygCache.loaded = qtrue;
    Q_strncpyz(olygCache.key, key, sizeof(olygCache.key));
    olygCache.haveRecord = OLYG_Load(key, OLYG_KIND_RECORD, &olygCache.record);
    olygCache.haveBot = OLYG_Load(key, OLYG_KIND_BOT, &olygCache.bot);
}

static qboolean OLYG_Save(const olyGhost_t *g) {
    char path[MAX_QPATH];
    fileHandle_t f;
    int len = OLYG_Encode(g, olygFileBuf, sizeof(olygFileBuf));

    if (len <= 0) {
        G_Printf("olympics: a ghost of %s does not fit in a file, not saved\n", g->key);
        return qfalse;
    }
    OLYG_Path(g->key, g->kind, path, sizeof(path));
    trap_FS_FOpenFile(path, &f, FS_WRITE);
    if (!f) {
        G_Printf("olympics: could not write %s\n", path);
        return qfalse;
    }
    trap_FS_Write(olygFileBuf, len, f);
    trap_FS_FCloseFile(f);
    G_LogPrintf("Olympics: ghost saved %s %s %d %d samples %d bytes %s\n",
                g->kind == OLYG_KIND_BOT ? "demo" : (g->flags & OLYG_FLAG_VERIFIED) ? "record" : "record-unverified",
                g->key, g->score, g->numSamples, len, g->name);
    return qtrue;
}

/*
==============================================================================
Recording
==============================================================================
*/

static void OLYG_Capture(const gentity_t *ent, olyGhostSample_t *s) {
    const playerState_t *ps = &ent->client->ps;
    int k;

    Com_Memset(s, 0, sizeof(*s));
    for (k = 0; k < 3; k++) {
        s->origin[k] = (int)floor(ps->origin[k] * 8.0f + 0.5f);
    }
    s->angles[0] = (unsigned short)(ANGLE2SHORT(ps->viewangles[PITCH]) & 0xffff);
    s->angles[1] = (unsigned short)(ANGLE2SHORT(ps->viewangles[YAW]) & 0xffff);
    s->legsAnim = (unsigned char)ps->legsAnim;
    s->torsoAnim = (unsigned char)ps->torsoAnim;
    s->weapon = (unsigned char)ps->weapon;
    s->misc = (unsigned char)((ps->movementDir & OLYG_MISC_DIR) | ((ps->eFlags & EF_FIRING) ? OLYG_MISC_FIRING : 0));
}

// The events (jump, shot, jump pad) the client's player state made since the last look.
static void OLYG_TakeEvents(const gentity_t *ent, olygRec_t *r) {
    const playerState_t *ps = &ent->client->ps;
    int seq = r->eventSeq;

    if (ps->eventSequence - seq > MAX_PS_EVENTS || seq > ps->eventSequence) {
        seq = ps->eventSequence - MAX_PS_EVENTS;
    }
    for (; seq < ps->eventSequence; seq++) {
        int ev = ps->events[seq & (MAX_PS_EVENTS - 1)] & ~EV_EVENT_BITS;

        if (OLYG_EventAllowed(ev) && r->numPending < OLYG_MAX_EVENTS) {
            r->pending[r->numPending] = (unsigned char)ev;
            r->pendingParm[r->numPending] = (unsigned char)ps->eventParms[seq & (MAX_PS_EVENTS - 1)];
            r->numPending++;
        }
    }
    r->eventSeq = ps->eventSequence;
}

static void OLYG_StopRecording(int clientNum) {
    olygRec_t *r = &olygRec[clientNum];

    if (r->on && r->slot >= 0 && r->slot < OLYG_REC_SLOTS) {
        olygSlotUsed[r->slot] = qfalse;
    }
    Com_Memset(r, 0, sizeof(*r));
    r->slot = -1;
}

static void OLYG_StartRecording(gentity_t *ent) {
    olygRec_t *r = &olygRec[ent - g_entities];
    int i;

    for (i = 0; i < OLYG_REC_SLOTS && olygSlotUsed[i]; i++) {
    }
    if (i == OLYG_REC_SLOTS) {
        return;  // all slots recording: this run is not
    }
    Com_Memset(r, 0, sizeof(*r));
    olygSlotUsed[i] = qtrue;
    r->on = qtrue;
    r->slot = i;
    r->nextSample = level.time;
    r->eventSeq = ent->client->ps.eventSequence;
    Q_strncpyz(r->key, oly.key, sizeof(r->key));
}

static void OLYG_Append(gentity_t *ent, olygRec_t *r) {
    olyGhostSample_t *buf = olygRecBuf[r->slot];
    int k;

    if (r->count >= OLYG_MAX_SAMPLES) {
        r->overflow = qtrue;
        return;
    }
    OLYG_Capture(ent, &buf[r->count]);
    buf[r->count].numEvents = (unsigned char)r->numPending;
    for (k = 0; k < r->numPending; k++) {
        buf[r->count].events[k] = r->pending[k];
        buf[r->count].eventParms[k] = r->pendingParm[k];
    }
    r->numPending = 0;
    r->count++;
}

// Who records: bots in practice and competition (their demo run), players
// in competition (only a record is kept). One run each, from the moment the
// attempt starts (with a moment of standing at the start) to its mark.
static void OLYG_RecordFrame(void) {
    qboolean live = OLY_Live() && OLYG_Ghostable(oly.event) && !level.intermissionTime;
    int i;

    for (i = 0; i < level.maxclients; i++) {
        gentity_t *ent = &g_entities[i];
        olygRec_t *r = &olygRec[i];
        const olyClient_t *oc = &olyClients[i];
        qboolean bot = (ent->r.svFlags & SVF_BOT) ? qtrue : qfalse;
        qboolean attempt = live && ent->inuse && ent->client && OLY_IsPlaying(ent) &&
                           ent->client->ps.pm_type == PM_NORMAL && oc->state != ATT_IDLE &&
                           (bot || oly.phase == OLY_PHASE_ACTIVE);

        if (!attempt || (r->on && strcmp(r->key, oly.key))) {
            if (r->on) {
                OLYG_StopRecording(i);
            }
            if (!attempt) {
                continue;
            }
        }
        if (!r->on) {
            OLYG_StartRecording(ent);
            if (!r->on) {
                continue;
            }
        }
        OLYG_TakeEvents(ent, r);
        if (level.time < r->nextSample || r->overflow) {
            continue;
        }
        if (oc->state == ATT_ARMED && oc->stillSince && r->count >= OLYG_LEAD) {
            // standing still at the start (armed lasts the whole run-up in
            // some events): keep only the last moment of it
            memmove(&olygRecBuf[r->slot][0], &olygRecBuf[r->slot][1], (r->count - 1) * sizeof(olyGhostSample_t));
            r->count--;
        }
        OLYG_Append(ent, r);
        r->nextSample += OLYG_SAMPLE_MSEC;
        if (r->nextSample <= level.time) {
            r->nextSample = level.time + OLYG_SAMPLE_MSEC;
        }
    }
}

// A run with a mark (OLY_RecordMark). recordPool: the pool where it is now
// the server record (OLY_POOL_VERIFIED or OLY_POOL_UNVERIFIED), else -1.
void OLYG_Mark(gentity_t *ent, int score, int recordPool) {
    int clientNum = ent - g_entities;
    qboolean bot;
    olygRec_t *r;
    char name[OLYG_NAME_MAX];
    qtime_t t;

    if (clientNum < 0 || clientNum >= MAX_CLIENTS || !ent->client || score == OLY_NO_SCORE || !oly.event) {
        return;
    }
    r = &olygRec[clientNum];
    bot = (ent->r.svFlags & SVF_BOT) ? qtrue : qfalse;
    if (!r->on || r->overflow || strcmp(r->key, oly.key) || !OLYG_Ghostable(oly.event)) {
        return;
    }
    if (!bot && recordPool != OLY_POOL_VERIFIED && recordPool != OLY_POOL_UNVERIFIED) {
        return;
    }
    OLYG_TakeEvents(ent, r);
    OLYG_Append(ent, r);  // this moment ends the run
    if (r->overflow || r->count < 2) {
        return;
    }

    OLYG_CacheFor(oly.key);
    if (bot) {
        if (olygCache.haveBot && !OLY_Better(score, olygCache.bot.score)) {
            return;  // the demo run stays the best bot run
        }
    } else if (recordPool == OLY_POOL_UNVERIFIED && olygCache.haveRecord &&
               (olygCache.record.flags & OLYG_FLAG_VERIFIED)) {
        return;  // a verified record's run is not replaced by an unverified one
    }

    Com_Memset(&olygTmp, 0, sizeof(olygTmp));
    olygTmp.kind = bot ? OLYG_KIND_BOT : OLYG_KIND_RECORD;
    olygTmp.flags = (!bot && recordPool == OLY_POOL_VERIFIED) ? OLYG_FLAG_VERIFIED : 0;
    olygTmp.score = score;
    olygTmp.sampleMsec = OLYG_SAMPLE_MSEC;
    Q_strncpyz(olygTmp.key, oly.key, sizeof(olygTmp.key));
    OLYG_CleanText(ent->client->pers.netname, name, sizeof(name));
    Q_strncpyz(olygTmp.name, name, sizeof(olygTmp.name));
    trap_RealTime(&t);
    Com_sprintf(olygTmp.date, sizeof(olygTmp.date), "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1,
                t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    olygTmp.numSamples = r->count;
    Com_Memcpy(olygTmp.samples, olygRecBuf[r->slot], r->count * sizeof(olyGhostSample_t));
    if (!OLYG_Save(&olygTmp)) {
        return;
    }
    if (bot) {
        Com_Memcpy(&olygCache.bot, &olygTmp, sizeof(olygTmp));
        olygCache.haveBot = qtrue;
    } else {
        Com_Memcpy(&olygCache.record, &olygTmp, sizeof(olygTmp));
        olygCache.haveRecord = qtrue;
    }
    if (!strcmp(olygPlay.key, oly.key)) {
        olygPlay.dirty = qtrue;
    }
}

void OLYG_ClientGone(int clientNum) {
    if (clientNum < 0 || clientNum >= MAX_CLIENTS) {
        return;
    }
    OLYG_StopRecording(clientNum);
    if (olygPlay.ent && olygPlay.modelClient == clientNum) {
        olygPlay.modelClient = -1;  // the ghost takes another model at the next frame
    }
}

/*
==============================================================================
Playback
==============================================================================
*/

static void OLYG_PublishLabel(void) {
    char cs[MAX_STRING_CHARS];

    if (olygPlay.ent) {
        Com_sprintf(cs, sizeof(cs), "%d %s", (int)(olygPlay.ent - g_entities), olygPlay.label);
    } else {
        cs[0] = '\0';
    }
    if (strcmp(cs, olygConfig)) {
        Q_strncpyz(olygConfig, cs, sizeof(olygConfig));
        trap_SetConfigstring(CS_OLY_GHOST, cs);
    }
}

static void OLYG_Free(void) {
    if (olygPlay.ent) {
        G_LogPrintf("Olympics: ghost off %s\n", oly.event ? oly.event->name : "-");
        if (olygPlay.ent->inuse && olygPlay.ent->classname && !strcmp(olygPlay.ent->classname, "oly_ghost")) {
            G_FreeEntity(olygPlay.ent);
        }
        olygPlay.ent = NULL;
    }
    olygPlay.have = qfalse;
    olygPlay.key[0] = '\0';
    OLYG_PublishLabel();
}

// The client whose player model the ghost wears: the ghost's own player when
// they are here, else a bot, else a spectator, else anyone in the game.
static int OLYG_ModelClient(void) {
    int i, best = -1, bestRank = 0;

    for (i = 0; i < level.maxclients; i++) {
        gclient_t *cl = &level.clients[i];
        int rank;

        if (!g_entities[i].inuse || cl->pers.connected != CON_CONNECTED) {
            continue;
        }
        if (olygPlay.have && olygPlay.g.name[0] && !strcmp(cl->pers.netname, olygPlay.g.name)) {
            rank = 4;
        } else if (g_entities[i].r.svFlags & SVF_BOT) {
            rank = 3;
        } else if (cl->sess.sessionTeam == TEAM_SPECTATOR) {
            rank = 2;
        } else {
            rank = 1;
        }
        if (rank > bestRank) {
            best = i;
            bestRank = rank;
        }
    }
    return best;
}

// "Record: Name 7.42 m" or "Demo: 7.42 m (Sarge)"
static void OLYG_MakeLabel(void) {
    char name[OLYG_NAME_MAX];
    const char *mark = OLY_FormatScore(oly.event->name, olygPlay.g.score);

    OLYG_CleanText(olygPlay.g.name, name, sizeof(name));
    if (olygPlay.g.kind == OLYG_KIND_RECORD) {
        Com_sprintf(olygPlay.label, sizeof(olygPlay.label), "Record%s: %s^7 %s",
                    (olygPlay.g.flags & OLYG_FLAG_VERIFIED) ? "" : " (unverified)", name, mark);
    } else {
        Com_sprintf(olygPlay.label, sizeof(olygPlay.label), "Demo: %s (%s^7)", mark, name);
    }
}

// Takes the key's best run for playback: the record's, else the bot's demo.
static qboolean OLYG_Pick(void) {
    OLYG_CacheFor(oly.key);
    if (olygCache.haveRecord) {
        Com_Memcpy(&olygPlay.g, &olygCache.record, sizeof(olygPlay.g));
    } else if (olygCache.haveBot) {
        Com_Memcpy(&olygPlay.g, &olygCache.bot, sizeof(olygPlay.g));
    } else {
        return qfalse;
    }
    olygPlay.have = qtrue;
    olygPlay.dirty = qfalse;
    Q_strncpyz(olygPlay.key, oly.key, sizeof(olygPlay.key));
    OLYG_MakeLabel();
    return qtrue;
}

static void OLYG_Spawn(void) {
    gentity_t *e = G_Spawn();

    e->classname = "oly_ghost";
    e->s.eType = ET_PLAYER;
    e->s.powerups = 1 << PW_INVIS;  // the see-through shell, on any client
    e->s.solid = 0;
    e->r.contents = 0;
    e->clipmask = 0;
    e->takedamage = qfalse;
    e->r.ownerNum = ENTITYNUM_NONE;
    e->s.groundEntityNum = ENTITYNUM_NONE;
    e->s.otherEntityNum = ENTITYNUM_NONE;
    VectorSet(e->r.mins, -15, -15, -24);
    VectorSet(e->r.maxs, 15, 15, 32);
    olygPlay.ent = e;
}

static void OLYG_Restart(void) {
    olygPlay.start = level.time;
    olygPlay.lastIndex = -1;
    if (olygPlay.ent) {
        olygPlay.ent->s.eFlags ^= EF_TELEPORT_BIT;  // from the end back to the start: no sliding across
    }
}

static void OLYG_Place(void) {
    const olyGhost_t *g = &olygPlay.g;
    gentity_t *e = olygPlay.ent;
    const olyGhostSample_t *a, *b;
    int dur = (g->numSamples - 1) * g->sampleMsec;
    int t = level.time - olygPlay.start;
    int i, j, k;
    float frac;
    vec3_t from, to, origin, angles;

    if (t > dur + OLYG_HOLD) {
        if (olygPlay.dirty) {
            OLYG_Pick();  // a better run was saved: it plays from now on
            g = &olygPlay.g;
            dur = (g->numSamples - 1) * g->sampleMsec;
        }
        OLYG_Restart();
        t = 0;
    }
    if (t < 0) {
        t = 0;
    }
    if (t > dur) {
        t = dur;
    }
    i = t / g->sampleMsec;
    if (i >= g->numSamples - 1) {
        i = g->numSamples - 1;
        frac = 0;
    } else {
        frac = (float)(t - i * g->sampleMsec) / g->sampleMsec;
    }
    a = &g->samples[i];
    b = &g->samples[i + 1 < g->numSamples ? i + 1 : i];
    for (k = 0; k < 3; k++) {
        from[k] = a->origin[k] / 8.0f;
        to[k] = b->origin[k] / 8.0f;
    }
    if (Distance(from, to) > OLYG_TELEPORT_DIST) {
        frac = 0;  // a teleport in the run: no sliding across it
    }
    for (k = 0; k < 3; k++) {
        origin[k] = from[k] + frac * (to[k] - from[k]);
    }
    angles[PITCH] = LerpAngle(SHORT2ANGLE(a->angles[0]), SHORT2ANGLE(b->angles[0]), frac);
    angles[YAW] = LerpAngle(SHORT2ANGLE(a->angles[1]), SHORT2ANGLE(b->angles[1]), frac);
    angles[ROLL] = 0;

    // the samples passed since the last frame: their events, and their teleports
    for (j = olygPlay.lastIndex + 1; j <= i; j++) {
        const olyGhostSample_t *s = &g->samples[j];

        for (k = 0; k < s->numEvents; k++) {
            G_AddEvent(e, s->events[k], s->eventParms[k]);
        }
        if (j > 0) {
            vec3_t p, q;

            for (k = 0; k < 3; k++) {
                p[k] = g->samples[j - 1].origin[k] / 8.0f;
                q[k] = s->origin[k] / 8.0f;
            }
            if (Distance(p, q) > OLYG_TELEPORT_DIST) {
                e->s.eFlags ^= EF_TELEPORT_BIT;
            }
        }
    }
    olygPlay.lastIndex = i;

    e->s.clientNum = olygPlay.modelClient;
    e->s.pos.trType = TR_INTERPOLATE;
    VectorCopy(origin, e->s.pos.trBase);
    for (k = 0; k < 3; k++) {
        e->s.pos.trDelta[k] = (to[k] - from[k]) * 1000.0f / g->sampleMsec;
    }
    e->s.apos.trType = TR_INTERPOLATE;
    VectorCopy(angles, e->s.apos.trBase);
    VectorCopy(origin, e->r.currentOrigin);
    VectorCopy(angles, e->r.currentAngles);
    e->s.angles2[YAW] = a->misc & OLYG_MISC_DIR;
    e->s.legsAnim = a->legsAnim;
    e->s.torsoAnim = a->torsoAnim;
    e->s.weapon = a->weapon;
    if (a->misc & OLYG_MISC_FIRING) {
        e->s.eFlags |= EF_FIRING;
    } else {
        e->s.eFlags &= ~EF_FIRING;
    }
    e->s.powerups = 1 << PW_INVIS;
    trap_LinkEntity(e);
}

static void OLYG_PlayFrame(void) {
    int phase = oly.phase;
    qboolean want = oly_ghost.integer > 0 && OLYG_Ghostable(oly.event) && !level.intermissionTime &&
                    !level.intermissionQueued &&
                    (phase == OLY_PHASE_INTRO || phase == OLY_PHASE_PRACTICE ||
                     (phase == OLY_PHASE_ACTIVE && oly_ghost.integer >= 2));

    if (!want) {
        if (olygPlay.ent || olygPlay.have) {
            OLYG_Free();
        }
        return;
    }
    if (!olygPlay.have || strcmp(olygPlay.key, oly.key)) {
        if (olygPlay.ent) {
            OLYG_Free();
        }
        if (!OLYG_Pick()) {
            return;
        }
        olygPlay.modelClient = -1;
    }
    if (olygPlay.modelClient < 0 || !g_entities[olygPlay.modelClient].inuse ||
        level.clients[olygPlay.modelClient].pers.connected != CON_CONNECTED) {
        olygPlay.modelClient = OLYG_ModelClient();
        if (olygPlay.modelClient < 0) {
            if (olygPlay.ent) {
                OLYG_Free();  // nobody to see it
            }
            return;
        }
    }
    if (!olygPlay.ent) {
        OLYG_Spawn();
        OLYG_Restart();
        G_LogPrintf("Olympics: ghost on %s %s %d\n", oly.event->name,
                    olygPlay.g.kind == OLYG_KIND_RECORD ? "record" : "demo", (int)(olygPlay.ent - g_entities));
    }
    if ((olygPlay.announced != oly.event || olygPlay.announcedRound != olygRound) && phase != OLY_PHASE_ACTIVE) {
        olygPlay.announced = oly.event;
        olygPlay.announcedRound = olygRound;
        OLY_ChatLines(va("^5Ghost:^7 %s^7, at the start", olygPlay.label));
    }
    OLYG_Place();
    OLYG_PublishLabel();
}

void OLYG_Frame(void) {
    trap_Cvar_Update(&oly_ghost);
    if (oly.phase == OLY_PHASE_INTRO && (olygLastPhase != OLY_PHASE_INTRO || olygLastEvent != oly.event)) {
        olygRound++;
    }
    olygLastPhase = oly.phase;
    olygLastEvent = oly.event;
    OLYG_RecordFrame();
    OLYG_PlayFrame();
}

void OLYG_Init(void) {
    int i;

    Com_Memset(&olygCache, 0, sizeof(olygCache));
    Com_Memset(&olygPlay, 0, sizeof(olygPlay));
    Com_Memset(olygSlotUsed, 0, sizeof(olygSlotUsed));
    for (i = 0; i < MAX_CLIENTS; i++) {
        Com_Memset(&olygRec[i], 0, sizeof(olygRec[i]));
        olygRec[i].slot = -1;
    }
    olygPlay.modelClient = -1;
    olygRound = 0;
    olygLastPhase = OLY_PHASE_IDLE;
    olygLastEvent = NULL;
    olygConfig[0] = '\0';
    trap_SetConfigstring(CS_OLY_GHOST, "");  // a map_restart keeps the configstrings
}

void OLYG_Shutdown(void) {
    olygPlay.ent = NULL;  // the entities go with the level
    olygPlay.have = qfalse;
}

/*
==============================================================================
Commands
==============================================================================
*/

// oly_ghost_clear <event>: the event's ghost files are emptied (all its keys:
// every map, station and rules). The event must be one of the tables'; the
// files are found by the prefix of the names OLYG_Path makes.
static void OLYG_Clear(int clientNum, const char *arg) {
    static char list[65536];
    const olyEvent_t *ev = arg[0] ? OLY_FindEvent(arg) : NULL;
    char prefix[24], path[MAX_QPATH];
    char *name;
    int i, n, numFiles, cleared = 0;

    if (!ev) {
        const char *msg = "usage: oly_ghost_clear <event>";

        if (clientNum < 0) {
            G_Printf("%s\n", msg);
        } else {
            OLY_Print(clientNum, msg);
        }
        return;
    }
    for (i = n = 0; ev->name[i] && n < 16; i++) {
        char c = ev->name[i];

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            prefix[n++] = c;
        }
    }
    prefix[n++] = '-';
    prefix[n] = '\0';
    numFiles = trap_FS_GetFileList("olympics/ghosts", ".ghost", list, sizeof(list));
    name = list;
    for (i = 0; i < numFiles; i++) {
        int len = (int)strlen(name);

        if (!Q_strncmp(name, prefix, n) && !strchr(name, '/') && !strchr(name, '\\') && !strstr(name, "..") &&
            len < MAX_QPATH - 17) {
            fileHandle_t f;

            Com_sprintf(path, sizeof(path), "olympics/ghosts/%s", name);
            if (trap_FS_FOpenFile(path, &f, FS_READ) > 0) {
                trap_FS_FCloseFile(f);
                trap_FS_FOpenFile(path, &f, FS_WRITE);  // empty: no ghost
                if (f) {
                    trap_FS_FCloseFile(f);
                    cleared++;
                }
            } else if (f) {
                trap_FS_FCloseFile(f);
            }
        }
        name += len + 1;
    }
    olygCache.loaded = qfalse;
    if (olygPlay.have && oly.event == ev) {
        OLYG_Free();
    }
    G_LogPrintf("Olympics: ghost clear %s %d files%s\n", ev->name, cleared,
                clientNum >= 0 ? va(" by %d", clientNum) : "");
    if (clientNum >= 0) {
        OLY_Print(clientNum, va("Olympics: %d ghost files of %s cleared.", cleared, ev->name));
    } else {
        G_Printf("olympics: %d ghost files of %s cleared\n", cleared, ev->name);
    }
}

// oly_ghost_clear from an admin's client
void OLYG_AdminClear(int clientNum, const char *arg) {
    OLYG_Clear(clientNum, arg);
}

qboolean OLYG_ConsoleCommand(const char *cmd) {
    char arg[64];

    if (!Q_stricmp(cmd, "oly_ghost_clear")) {
        if (!OLY_Enabled()) {
            G_Printf("olympics is not enabled\n");
            return qtrue;
        }
        trap_Argv(1, arg, sizeof(arg));
        OLYG_Clear(-1, arg);
        return qtrue;
    }
    if (!Q_stricmp(cmd, "oly_ghost_status")) {
        if (!olygPlay.ent) {
            G_Printf("olympics: ghost none (oly_ghost %d, %s)\n", oly_ghost.integer, olyPhaseNames[oly.phase]);
        } else {
            G_Printf("olympics: ghost %s %s entity %d model %d at %.0f %.0f %.0f, sample %d of %d, %s\n",
                     oly.event ? oly.event->name : "-", olygPlay.g.kind == OLYG_KIND_RECORD ? "record" : "demo",
                     (int)(olygPlay.ent - g_entities), olygPlay.modelClient, olygPlay.ent->r.currentOrigin[0],
                     olygPlay.ent->r.currentOrigin[1], olygPlay.ent->r.currentOrigin[2], olygPlay.lastIndex + 1,
                     olygPlay.g.numSamples, olygPlay.label);
        }
        return qtrue;
    }
    return qfalse;
}
