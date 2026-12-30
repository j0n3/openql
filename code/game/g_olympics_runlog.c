// Olympics run logs (O-53): the codec, no traps (the regression test links
// it alone). The format is in g_olympics_fair.h. Every read is bounded by
// the data's length: a file is checked whole (magic, version, sizes,
// checksum) before a record is read, and a record that runs past the end
// stops the reader.

#include "../qcommon/q_shared.h"
#include "bg_public.h"
#include "g_olympics_fair.h"

unsigned OLYRL_Crc32(const byte *data, int len) {
    unsigned crc = 0xffffffffu;
    int i, k;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

/*
==============================================================================
Writing
==============================================================================
*/

static qboolean W_Room(const olyRunWriter_t *w, int n) {
    return w->len + n <= (int)sizeof(w->buf);
}

static void W_U8(olyRunWriter_t *w, int v) {
    w->buf[w->len++] = (byte)v;
}

static void W_U16(olyRunWriter_t *w, int v) {
    W_U8(w, v & 0xff);
    W_U8(w, (v >> 8) & 0xff);
}

static void W_U32(olyRunWriter_t *w, unsigned v) {
    W_U16(w, (int)(v & 0xffff));
    W_U16(w, (int)(v >> 16));
}

static void W_F32(olyRunWriter_t *w, float f) {
    unsigned u;

    memcpy(&u, &f, 4);
    W_U32(w, u);
}

static void W_Varint(olyRunWriter_t *w, unsigned v) {
    while (v >= 0x80) {
        W_U8(w, (int)(v & 0x7f) | 0x80);
        v >>= 7;
    }
    W_U8(w, (int)v);
}

// The start: the state the run starts from, and what the replay needs to
// know. The mark's own fields come with OLYRL_Finish.
void OLYRL_Begin(olyRunWriter_t *w, const playerState_t *start, int fixedMsec, int tracemask) {
    const byte *ps = (const byte *)start;
    int words = (int)(sizeof(playerState_t) / 4), i;

    w->len = 0;
    w->full = qfalse;
    w->numCmds = 0;
    memset(&w->last, 0, sizeof(w->last));
    w->last.serverTime = start->commandTime;
    W_U32(w, (unsigned)fixedMsec);
    W_U32(w, (unsigned)tracemask);
    w->truncatedAt = w->len;
    W_U8(w, 0);
    W_U16(w, words);
    for (i = 0; i < words * 4; i++) {
        W_U8(w, ps[i]);
    }
    w->recStart = w->len;
}

// Room left for the key and the mark's fields in the file (OLYRL_Finish).
#define OLYRL_TAIL_ROOM (OLYRL_HEADER + 1 + 128 + 8 + 1 + 4 + 4)

static qboolean W_Full(olyRunWriter_t *w, int need) {
    if (w->full || !W_Room(w, need + OLYRL_TAIL_ROOM)) {
        w->full = qtrue;
        w->buf[w->truncatedAt] = 1;
        return qtrue;
    }
    return qfalse;
}

qboolean OLYRL_Cmd(olyRunWriter_t *w, const usercmd_t *cmd) {
    int mask = 0, i, dt;

    if (W_Full(w, 32)) {
        return qfalse;
    }
    for (i = 0; i < 3; i++) {
        if ((short)cmd->angles[i] != (short)w->last.angles[i]) {
            mask |= 1 << i;
        }
    }
    if (cmd->buttons != w->last.buttons) {
        mask |= 0x08;
    }
    if (cmd->forwardmove != w->last.forwardmove || cmd->rightmove != w->last.rightmove ||
        cmd->upmove != w->last.upmove) {
        mask |= 0x10;
    }
    if (cmd->weapon != w->last.weapon || cmd->weaponPrimary != w->last.weaponPrimary || cmd->fov != w->last.fov) {
        mask |= 0x20;
    }
    dt = cmd->serverTime - w->last.serverTime;
    if (dt < 0) {
        dt = 0;  // the server never moves back in time; a log that would is cut here
    }
    W_U8(w, OLYRL_CMD);
    W_Varint(w, (unsigned)dt);
    W_U8(w, mask);
    for (i = 0; i < 3; i++) {
        if (mask & (1 << i)) {
            W_U16(w, cmd->angles[i] & 0xffff);
        }
    }
    if (mask & 0x08) {
        W_Varint(w, (unsigned)cmd->buttons);
    }
    if (mask & 0x10) {
        W_U8(w, (byte)cmd->forwardmove);
        W_U8(w, (byte)cmd->rightmove);
        W_U8(w, (byte)cmd->upmove);
    }
    if (mask & 0x20) {
        W_U8(w, cmd->weapon);
        W_U8(w, cmd->weaponPrimary);
        W_U8(w, cmd->fov);
    }
    dt += w->last.serverTime;
    w->last = *cmd;
    w->last.serverTime = dt;  // as written
    w->numCmds++;
    return qtrue;
}

qboolean OLYRL_Sync(olyRunWriter_t *w, const olyRunSync_t *sync) {
    const unsigned *words = (const unsigned *)sync;
    int i;

    if (W_Full(w, 1 + OLYRL_SYNC_WORDS * 4)) {
        return qfalse;
    }
    W_U8(w, OLYRL_SYNC);
    for (i = 0; i < OLYRL_SYNC_WORDS; i++) {
        W_U32(w, words[i]);
    }
    w->last.serverTime = sync->commandTime;  // the next command's time counts from here
    return qtrue;
}

qboolean OLYRL_Check(olyRunWriter_t *w, const vec3_t origin, const vec3_t velocity) {
    int i;

    if (W_Full(w, 1 + 24)) {
        return qfalse;
    }
    W_U8(w, OLYRL_CHECK);
    for (i = 0; i < 3; i++) {
        W_F32(w, origin[i]);
    }
    for (i = 0; i < 3; i++) {
        W_F32(w, velocity[i]);
    }
    return qtrue;
}

int OLYRL_Finish(const olyRunWriter_t *w, const char *key, uint64_t id, int pool, int score, int flags, byte *out,
                 int size) {
    static olyRunWriter_t pay;  // the payload, put together here
    int keyLen = key ? (int)strlen(key) : 0;
    unsigned crc;

    if (keyLen > 127 || w->len < w->recStart || w->recStart <= 0) {
        return 0;
    }
    pay.len = 0;
    W_U8(&pay, keyLen);
    memcpy(pay.buf + pay.len, key, keyLen);
    pay.len += keyLen;
    W_U32(&pay, (unsigned)(id & 0xffffffffu));
    W_U32(&pay, (unsigned)(id >> 32));
    W_U8(&pay, pool);
    W_U32(&pay, (unsigned)score);
    W_U32(&pay, (unsigned)flags);
    if (!W_Room(&pay, w->len) || OLYRL_HEADER + pay.len + w->len > size || OLYRL_HEADER + pay.len + w->len >
                                                                               OLYRL_MAX_FILE) {
        return 0;
    }
    memcpy(pay.buf + pay.len, w->buf, w->len);
    pay.len += w->len;
    crc = OLYRL_Crc32(pay.buf, pay.len);
    memcpy(out, OLYRL_MAGIC, 6);
    out[6] = OLYRL_VERSION & 0xff;
    out[7] = (OLYRL_VERSION >> 8) & 0xff;
    out[8] = pay.len & 0xff;
    out[9] = (pay.len >> 8) & 0xff;
    out[10] = (pay.len >> 16) & 0xff;
    out[11] = (pay.len >> 24) & 0xff;
    out[12] = crc & 0xff;
    out[13] = (crc >> 8) & 0xff;
    out[14] = (crc >> 16) & 0xff;
    out[15] = (crc >> 24) & 0xff;
    memcpy(out + OLYRL_HEADER, pay.buf, pay.len);
    return OLYRL_HEADER + pay.len;
}

/*
==============================================================================
Reading
==============================================================================
*/

typedef struct {
    const byte *p;
    int len, pos;
    qboolean bad;
} reader_t;

static int R_U8(reader_t *r) {
    if (r->pos + 1 > r->len) {
        r->bad = qtrue;
        return 0;
    }
    return r->p[r->pos++];
}

static int R_U16(reader_t *r) {
    int lo = R_U8(r);

    return lo | (R_U8(r) << 8);
}

static unsigned R_U32(reader_t *r) {
    unsigned lo = (unsigned)R_U16(r);

    return lo | ((unsigned)R_U16(r) << 16);
}

static float R_F32(reader_t *r) {
    unsigned u = R_U32(r);
    float f;

    memcpy(&f, &u, 4);
    return f;
}

static unsigned R_Varint(reader_t *r) {
    unsigned v = 0;
    int shift = 0, b;

    do {
        b = R_U8(r);
        if (shift > 28) {
            r->bad = qtrue;
            return 0;
        }
        v |= (unsigned)(b & 0x7f) << shift;
        shift += 7;
    } while ((b & 0x80) && !r->bad);
    return v;
}

qboolean OLYRL_Open(const byte *data, int len, olyRunHeader_t *h) {
    reader_t r;
    unsigned payLen, crc;
    int keyLen;

    memset(h, 0, sizeof(*h));
    if (!data || len < OLYRL_HEADER || len > OLYRL_MAX_FILE || memcmp(data, OLYRL_MAGIC, 6)) {
        return qfalse;
    }
    if ((data[6] | (data[7] << 8)) != OLYRL_VERSION) {
        return qfalse;
    }
    payLen = data[8] | (data[9] << 8) | (data[10] << 16) | ((unsigned)data[11] << 24);
    crc = data[12] | (data[13] << 8) | (data[14] << 16) | ((unsigned)data[15] << 24);
    if (payLen != (unsigned)(len - OLYRL_HEADER) || OLYRL_Crc32(data + OLYRL_HEADER, (int)payLen) != crc) {
        return qfalse;
    }
    r.p = data + OLYRL_HEADER;
    r.len = (int)payLen;
    r.pos = 0;
    r.bad = qfalse;
    keyLen = R_U8(&r);
    if (r.bad || keyLen > 127 || r.pos + keyLen > r.len) {
        return qfalse;
    }
    memcpy(h->key, r.p + r.pos, keyLen);
    h->key[keyLen] = '\0';
    if ((int)strlen(h->key) != keyLen) {
        return qfalse;  // a NUL inside the key
    }
    r.pos += keyLen;
    h->id = R_U32(&r);
    h->id |= (uint64_t)R_U32(&r) << 32;
    h->pool = R_U8(&r);
    h->score = (int)R_U32(&r);
    h->flags = (int)R_U32(&r);
    h->fixedMsec = (int)R_U32(&r);
    h->tracemask = (int)R_U32(&r);
    h->truncated = R_U8(&r) ? qtrue : qfalse;
    h->psWords = R_U16(&r);
    if (r.bad || h->pool < 0 || h->pool > 2 || h->psWords <= 0 || h->psWords > OLYRL_MAX_PS_WORDS ||
        r.pos + h->psWords * 4 > r.len) {
        return qfalse;
    }
    h->psData = r.p + r.pos;
    r.pos += h->psWords * 4;
    h->records = r.p + r.pos;
    h->recordsLen = r.len - r.pos;
    return qtrue;
}

qboolean OLYRL_Next(const olyRunHeader_t *h, int *pos, usercmd_t *last, olyRunRecord_t *rec, qboolean *bad) {
    reader_t r;
    int type, i;

    *bad = qfalse;
    if (*pos < 0 || *pos >= h->recordsLen) {
        return qfalse;
    }
    r.p = h->records;
    r.len = h->recordsLen;
    r.pos = *pos;
    r.bad = qfalse;
    memset(rec, 0, sizeof(*rec));
    type = R_U8(&r);
    rec->type = type;
    switch (type) {
    case OLYRL_CMD: {
        unsigned dt = R_Varint(&r);
        int mask = R_U8(&r);

        if (dt > 60000 || (mask & ~0x3f)) {
            r.bad = qtrue;
            break;
        }
        rec->cmd = *last;
        rec->cmd.serverTime = last->serverTime + (int)dt;
        for (i = 0; i < 3; i++) {
            if (mask & (1 << i)) {
                rec->cmd.angles[i] = (short)R_U16(&r);
            }
        }
        if (mask & 0x08) {
            rec->cmd.buttons = (int)R_Varint(&r);
        }
        if (mask & 0x10) {
            rec->cmd.forwardmove = (signed char)R_U8(&r);
            rec->cmd.rightmove = (signed char)R_U8(&r);
            rec->cmd.upmove = (signed char)R_U8(&r);
        }
        if (mask & 0x20) {
            rec->cmd.weapon = (byte)R_U8(&r);
            rec->cmd.weaponPrimary = (byte)R_U8(&r);
            rec->cmd.fov = (byte)R_U8(&r);
        }
        if (!r.bad) {
            *last = rec->cmd;
        }
        break;
    }
    case OLYRL_SYNC: {
        unsigned *words = (unsigned *)&rec->sync;

        for (i = 0; i < OLYRL_SYNC_WORDS; i++) {
            words[i] = R_U32(&r);
        }
        if (!r.bad) {
            last->serverTime = rec->sync.commandTime;
        }
        break;
    }
    case OLYRL_CHECK:
        for (i = 0; i < 6; i++) {
            rec->check[i] = R_F32(&r);
        }
        break;
    default:
        r.bad = qtrue;
        break;
    }
    if (r.bad) {
        *bad = qtrue;
        return qfalse;
    }
    *pos = r.pos;
    return qtrue;
}

void OLYRL_SyncFromPS(olyRunSync_t *s, const playerState_t *ps) {
    memset(s, 0, sizeof(*s));
    s->commandTime = ps->commandTime;
    s->pm_type = ps->pm_type;
    s->pm_flags = ps->pm_flags;
    s->pm_time = ps->pm_time;
    VectorCopy(ps->origin, s->origin);
    VectorCopy(ps->velocity, s->velocity);
    s->weaponTime = ps->weaponTime;
    s->gravity = ps->gravity;
    s->speed = ps->speed;
    s->delta_angles[0] = ps->delta_angles[0];
    s->delta_angles[1] = ps->delta_angles[1];
    s->delta_angles[2] = ps->delta_angles[2];
    s->groundEntityNum = ps->groundEntityNum;
    s->movementDir = ps->movementDir;
    s->eFlags = ps->eFlags;
    s->weapon = ps->weapon;
    s->weaponstate = ps->weaponstate;
    VectorCopy(ps->viewangles, s->viewangles);
    s->jumpTime = ps->jumpTime;
    s->doubleJumped = ps->doubleJumped;
    s->crouchTime = ps->crouchTime;
    s->crouchSlideTime = ps->crouchSlideTime;
    s->health = ps->stats[STAT_HEALTH];
}

void OLYRL_SyncToPS(const olyRunSync_t *s, playerState_t *ps) {
    ps->commandTime = s->commandTime;
    ps->pm_type = s->pm_type;
    ps->pm_flags = s->pm_flags;
    ps->pm_time = s->pm_time;
    VectorCopy(s->origin, ps->origin);
    VectorCopy(s->velocity, ps->velocity);
    ps->weaponTime = s->weaponTime;
    ps->gravity = s->gravity;
    ps->speed = s->speed;
    ps->delta_angles[0] = s->delta_angles[0];
    ps->delta_angles[1] = s->delta_angles[1];
    ps->delta_angles[2] = s->delta_angles[2];
    ps->groundEntityNum = s->groundEntityNum;
    ps->movementDir = s->movementDir;
    ps->eFlags = s->eFlags;
    ps->weapon = s->weapon;
    ps->weaponstate = s->weaponstate;
    VectorCopy(s->viewangles, ps->viewangles);
    ps->jumpTime = s->jumpTime;
    ps->doubleJumped = s->doubleJumped;
    ps->crouchTime = s->crouchTime;
    ps->crouchSlideTime = s->crouchSlideTime;
    ps->stats[STAT_HEALTH] = s->health;
}
