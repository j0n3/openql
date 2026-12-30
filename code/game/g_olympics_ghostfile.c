// O-52: the ghost file (g_olympics_ghost.h has the layout). No engine calls:
// the records regression links this file alone and feeds it broken files.
// Files are untrusted: every read is bounds checked, every value range
// checked, and a file is taken whole or not at all.

#include "g_local.h"
#include "g_olympics_ghost.h"

#define OLYG_WORLD (131072 * 8)  // MAX_WORLD_COORD, in 1/8 units

static const char olygMagic[4] = {'O', 'Q', 'L', 'G'};

int OLYG_EventAllowed(int event) {
    switch (event) {
    case EV_JUMP:
    case EV_JUMP_PAD:
    case EV_FIRE_WEAPON:
        return 1;
    default:
        return 0;
    }
}

unsigned int OLYG_Checksum(const unsigned char *data, int len) {
    unsigned int h = 2166136261u;
    int i;

    for (i = 0; i < len; i++) {
        if (i >= 20 && i < 24) {
            continue;  // the checksum itself
        }
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

/*
==============================================================================
Writing
==============================================================================
*/

typedef struct {
    unsigned char *p;
    int size, len;
    int overflow;
} olygOut_t;

static void OLYG_Put(olygOut_t *o, unsigned int v, int bytes) {
    int i;

    if (o->len + bytes > o->size) {
        o->overflow = 1;
        return;
    }
    for (i = 0; i < bytes; i++) {
        o->p[o->len++] = (unsigned char)(v >> (8 * i));
    }
}

static int OLYG_TextOk(const char *s, int max) {
    int i;

    for (i = 0; s[i]; i++) {
        if (i >= max - 1 || (unsigned char)s[i] < 0x20 || (unsigned char)s[i] >= 0x7f) {
            return 0;
        }
    }
    return 1;
}

static void OLYG_PutText(olygOut_t *o, const char *s) {
    int i, n = (int)strlen(s);

    OLYG_Put(o, (unsigned int)n, 1);
    for (i = 0; i < n; i++) {
        OLYG_Put(o, (unsigned char)s[i], 1);
    }
}

static int OLYG_SampleOk(const olyGhostSample_t *s) {
    int k;

    for (k = 0; k < 3; k++) {
        if (s->origin[k] <= -OLYG_WORLD || s->origin[k] >= OLYG_WORLD) {
            return 0;
        }
    }
    if ((s->legsAnim & ~ANIM_TOGGLEBIT) >= MAX_TOTALANIMATIONS || (s->torsoAnim & ~ANIM_TOGGLEBIT) >= MAX_TOTALANIMATIONS ||
        s->weapon >= WP_NUM_WEAPONS || (s->misc & ~OLYG_MISC_ALL) || s->numEvents > OLYG_MAX_EVENTS) {
        return 0;
    }
    for (k = 0; k < s->numEvents; k++) {
        if (!OLYG_EventAllowed(s->events[k])) {
            return 0;
        }
    }
    return 1;
}

int OLYG_Encode(const olyGhost_t *g, unsigned char *out, int size) {
    olygOut_t o;
    const olyGhostSample_t *prev = NULL;
    int i, k, dataStart;
    unsigned int sum;

    if (!g || !out || (g->kind != OLYG_KIND_BOT && g->kind != OLYG_KIND_RECORD) || (g->flags & ~OLYG_FLAGS_ALL) ||
        g->sampleMsec < 10 || g->sampleMsec > 200 || g->numSamples < 2 || g->numSamples > OLYG_MAX_SAMPLES ||
        (g->numSamples - 1) * g->sampleMsec > OLYG_MAX_MSEC || !g->key[0] || !OLYG_TextOk(g->key, OLYG_KEY_MAX) ||
        !OLYG_TextOk(g->name, OLYG_NAME_MAX) || !OLYG_TextOk(g->date, OLYG_DATE_MAX) || size > OLYG_FILE_MAX) {
        return -1;
    }
    o.p = out;
    o.size = size;
    o.len = 0;
    o.overflow = 0;
    for (i = 0; i < 4; i++) {
        OLYG_Put(&o, (unsigned char)olygMagic[i], 1);
    }
    OLYG_Put(&o, OLYG_VERSION, 2);
    OLYG_Put(&o, (unsigned int)g->kind, 1);
    OLYG_Put(&o, (unsigned int)g->flags, 1);
    OLYG_Put(&o, (unsigned int)g->sampleMsec, 2);
    OLYG_Put(&o, (unsigned int)g->numSamples, 2);
    OLYG_Put(&o, (unsigned int)g->score, 4);
    OLYG_Put(&o, 0, 4);  // dataLen, below
    OLYG_Put(&o, 0, 4);  // checksum, below
    OLYG_PutText(&o, g->key);
    OLYG_PutText(&o, g->name);
    OLYG_PutText(&o, g->date);
    dataStart = o.len;

    for (i = 0; i < g->numSamples; i++) {
        const olyGhostSample_t *s = &g->samples[i];
        int flags = 0, d[3];

        if (!OLYG_SampleOk(s)) {
            return -1;
        }
        for (k = 0; k < 3; k++) {
            d[k] = prev ? s->origin[k] - prev->origin[k] : 0;
        }
        if (!prev || d[0] < -32768 || d[0] > 32767 || d[1] < -32768 || d[1] > 32767 || d[2] < -32768 || d[2] > 32767) {
            flags |= OLYG_S_ABS;
        }
        if (!prev || s->angles[0] != prev->angles[0] || s->angles[1] != prev->angles[1]) {
            flags |= OLYG_S_ANGLES;
        }
        if (!prev || s->legsAnim != prev->legsAnim) {
            flags |= OLYG_S_LEGS;
        }
        if (!prev || s->torsoAnim != prev->torsoAnim) {
            flags |= OLYG_S_TORSO;
        }
        if (!prev || s->weapon != prev->weapon) {
            flags |= OLYG_S_WEAPON;
        }
        if (!prev || s->misc != prev->misc) {
            flags |= OLYG_S_MISC;
        }
        if (s->numEvents) {
            flags |= OLYG_S_EVENTS;
        }
        OLYG_Put(&o, (unsigned int)flags, 1);
        for (k = 0; k < 3; k++) {
            if (flags & OLYG_S_ABS) {
                OLYG_Put(&o, (unsigned int)s->origin[k], 4);
            } else {
                OLYG_Put(&o, (unsigned int)d[k], 2);
            }
        }
        if (flags & OLYG_S_ANGLES) {
            OLYG_Put(&o, s->angles[0], 2);
            OLYG_Put(&o, s->angles[1], 2);
        }
        if (flags & OLYG_S_LEGS) {
            OLYG_Put(&o, s->legsAnim, 1);
        }
        if (flags & OLYG_S_TORSO) {
            OLYG_Put(&o, s->torsoAnim, 1);
        }
        if (flags & OLYG_S_WEAPON) {
            OLYG_Put(&o, s->weapon, 1);
        }
        if (flags & OLYG_S_MISC) {
            OLYG_Put(&o, s->misc, 1);
        }
        if (flags & OLYG_S_EVENTS) {
            OLYG_Put(&o, s->numEvents, 1);
            for (k = 0; k < s->numEvents; k++) {
                OLYG_Put(&o, s->events[k], 1);
                OLYG_Put(&o, s->eventParms[k], 1);
            }
        }
        if (o.overflow) {
            return -1;
        }
        prev = s;
    }
    if (o.overflow) {
        return -1;
    }
    {
        unsigned int dataLen = (unsigned int)(o.len - dataStart);

        for (i = 0; i < 4; i++) {
            out[16 + i] = (unsigned char)(dataLen >> (8 * i));
        }
    }
    sum = OLYG_Checksum(out, o.len);
    for (i = 0; i < 4; i++) {
        out[20 + i] = (unsigned char)(sum >> (8 * i));
    }
    return o.len;
}

/*
==============================================================================
Reading
==============================================================================
*/

typedef struct {
    const unsigned char *p;
    int len, pos;
    int bad;
} olygIn_t;

static unsigned int OLYG_Get(olygIn_t *in, int bytes) {
    unsigned int v = 0;
    int i;

    if (in->bad || bytes > in->len - in->pos) {
        in->bad = 1;
        return 0;
    }
    for (i = 0; i < bytes; i++) {
        v |= (unsigned int)in->p[in->pos++] << (8 * i);
    }
    return v;
}

// A length-prefixed text of at most max - 1 printable characters.
static int OLYG_GetText(olygIn_t *in, char *out, int max) {
    int i, n = (int)OLYG_Get(in, 1);

    out[0] = '\0';
    if (in->bad || n >= max || n > in->len - in->pos) {
        in->bad = 1;
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = in->p[in->pos++];

        if (c < 0x20 || c >= 0x7f) {
            in->bad = 1;
            out[0] = '\0';
            return 0;
        }
        out[i] = (char)c;
    }
    out[n] = '\0';
    return 1;
}

static const char *OLYG_Refuse(olyGhost_t *g, const char *why) {
    memset(g, 0, sizeof(*g));
    return why;
}

const char *OLYG_Decode(const unsigned char *data, int len, const char *expectKey, olyGhost_t *g) {
    olygIn_t in;
    unsigned int version, dataLen, sum;
    olyGhostSample_t cur;
    int i, k;

    memset(g, 0, sizeof(*g));
    if (!data || len < OLYG_HEADER_SIZE + 3) {
        return OLYG_Refuse(g, "too short");
    }
    if (len > OLYG_FILE_MAX) {
        return OLYG_Refuse(g, "too large");
    }
    if (memcmp(data, olygMagic, 4)) {
        return OLYG_Refuse(g, "not a ghost file");
    }
    in.p = data;
    in.len = len;
    in.pos = 4;
    in.bad = 0;
    version = OLYG_Get(&in, 2);
    if (version != OLYG_VERSION) {
        return OLYG_Refuse(g, "another version");
    }
    g->kind = (int)OLYG_Get(&in, 1);
    g->flags = (int)OLYG_Get(&in, 1);
    g->sampleMsec = (int)OLYG_Get(&in, 2);
    g->numSamples = (int)OLYG_Get(&in, 2);
    g->score = (int)OLYG_Get(&in, 4);
    dataLen = OLYG_Get(&in, 4);
    sum = OLYG_Get(&in, 4);
    if (sum != OLYG_Checksum(data, len)) {
        return OLYG_Refuse(g, "bad checksum");
    }
    if (g->kind != OLYG_KIND_BOT && g->kind != OLYG_KIND_RECORD) {
        return OLYG_Refuse(g, "bad kind");
    }
    if ((g->flags & ~OLYG_FLAGS_ALL) || (g->kind == OLYG_KIND_BOT && g->flags)) {
        return OLYG_Refuse(g, "bad flags");
    }
    if (g->sampleMsec < 10 || g->sampleMsec > 200 || g->numSamples < 2 || g->numSamples > OLYG_MAX_SAMPLES ||
        (g->numSamples - 1) * g->sampleMsec > OLYG_MAX_MSEC) {
        return OLYG_Refuse(g, "bad length");
    }
    if (g->score == 0x7fffffff) {
        return OLYG_Refuse(g, "no mark");
    }
    if (!OLYG_GetText(&in, g->key, sizeof(g->key)) || !g->key[0] || !OLYG_GetText(&in, g->name, sizeof(g->name)) ||
        !OLYG_GetText(&in, g->date, sizeof(g->date))) {
        return OLYG_Refuse(g, "bad text");
    }
    if (expectKey && strcmp(g->key, expectKey)) {
        return OLYG_Refuse(g, "another key");
    }
    if (dataLen != (unsigned int)(len - in.pos)) {
        return OLYG_Refuse(g, "bad data length");
    }

    memset(&cur, 0, sizeof(cur));
    for (i = 0; i < g->numSamples; i++) {
        int flags = (int)OLYG_Get(&in, 1);

        if (in.bad) {
            return OLYG_Refuse(g, "truncated");
        }
        if ((flags & ~OLYG_S_ALL) || (i == 0 && (flags & (OLYG_S_ALL & ~OLYG_S_EVENTS)) != (OLYG_S_ALL & ~OLYG_S_EVENTS))) {
            return OLYG_Refuse(g, "bad sample flags");
        }
        for (k = 0; k < 3; k++) {
            if (flags & OLYG_S_ABS) {
                cur.origin[k] = (int)OLYG_Get(&in, 4);
            } else {
                cur.origin[k] += (short)OLYG_Get(&in, 2);
            }
            if (cur.origin[k] <= -OLYG_WORLD || cur.origin[k] >= OLYG_WORLD) {
                return OLYG_Refuse(g, "outside the world");
            }
        }
        if (flags & OLYG_S_ANGLES) {
            cur.angles[0] = (unsigned short)OLYG_Get(&in, 2);
            cur.angles[1] = (unsigned short)OLYG_Get(&in, 2);
        }
        if (flags & OLYG_S_LEGS) {
            cur.legsAnim = (unsigned char)OLYG_Get(&in, 1);
        }
        if (flags & OLYG_S_TORSO) {
            cur.torsoAnim = (unsigned char)OLYG_Get(&in, 1);
        }
        if (flags & OLYG_S_WEAPON) {
            cur.weapon = (unsigned char)OLYG_Get(&in, 1);
        }
        if (flags & OLYG_S_MISC) {
            cur.misc = (unsigned char)OLYG_Get(&in, 1);
        }
        cur.numEvents = 0;
        if (flags & OLYG_S_EVENTS) {
            int n = (int)OLYG_Get(&in, 1);

            if (n < 1 || n > OLYG_MAX_EVENTS) {
                return OLYG_Refuse(g, "bad event count");
            }
            cur.numEvents = (unsigned char)n;
            for (k = 0; k < n; k++) {
                cur.events[k] = (unsigned char)OLYG_Get(&in, 1);
                cur.eventParms[k] = (unsigned char)OLYG_Get(&in, 1);
            }
        }
        for (k = cur.numEvents; k < OLYG_MAX_EVENTS; k++) {
            cur.events[k] = cur.eventParms[k] = 0;
        }
        if (in.bad) {
            return OLYG_Refuse(g, "truncated");
        }
        if (!OLYG_SampleOk(&cur)) {
            return OLYG_Refuse(g, "bad sample");
        }
        g->samples[i] = cur;
    }
    if (in.pos != len) {
        return OLYG_Refuse(g, "trailing bytes");
    }
    return NULL;
}

/*
==============================================================================
File names
==============================================================================
*/

// olympics/ghosts/<event>-<16 hex digits>[-bot].ghost: the event's name (up
// to the '@', letters and digits only, at most 16) and a 64-bit FNV-1a hash
// of the whole key. Built from the key alone: no name a player typed.
void OLYG_Path(const char *key, int kind, char *out, int size) {
    char ev[17];
    unsigned long long h = 14695981039346656037ull;
    int i, n = 0;

    for (i = 0; key[i]; i++) {
        h ^= (unsigned char)key[i];
        h *= 1099511628211ull;
    }
    for (i = 0; key[i] && key[i] != '@' && n < (int)sizeof(ev) - 1; i++) {
        char c = key[i];

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            ev[n++] = c;
        }
    }
    ev[n] = '\0';
    Com_sprintf(out, size, "olympics/ghosts/%s-%016llx%s.ghost", n ? ev : "event", h,
                kind == OLYG_KIND_BOT ? "-bot" : "");
}
