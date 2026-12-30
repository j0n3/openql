/*
 * O-52: the Olympics ghost file. Encodes runs and decodes them back, then
 * feeds the decoder broken files: every truncation, every flipped byte, and
 * random changes with the checksum made good again (so the sample parser
 * itself meets them). Ghost files are untrusted: the decoder must refuse
 * them or give a ghost whose every value is in range, and never read past
 * the end. Links the release game object alone. From the repository root:
 *
 * b=build/release-darwin-arm64/baseq3   (or build/release-linux-x86_64/baseq3)
 * cc -DQAGAME tests/olympics_ghost_regression.c "$b"/game/g_olympics_ghostfile.o \
 *    "$b"/qcommon/q_{math,shared}.o -lm -o build/olympics-ghost-test && build/olympics-ghost-test
 */
#include "../code/game/g_local.h"
#include "../code/game/g_olympics_ghost.h"
#undef NDEBUG /* the checks below do real work */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void QDECL Com_Error(int level, const char *error, ...) {
    va_list ap;

    (void)level;
    va_start(ap, error);
    vfprintf(stderr, error, ap);
    va_end(ap);
    abort();
}

void QDECL Com_Printf(const char *msg, ...) {
    va_list ap;

    va_start(ap, msg);
    vprintf(msg, ap);
    va_end(ap);
}

static olyGhost_t ghostA, ghostB;
static unsigned char buf[OLYG_FILE_MAX + 64];
static unsigned char work[OLYG_FILE_MAX + 64];
static unsigned int rng = 12345;

static unsigned int Rand(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static const char *key = "longjump@oly_stadium~1a2b3c4d#r3-cpm-0badf00d";

// A run: a run-up along x, a jump (events), a teleport, shots, turning.
static void MakeRun(olyGhost_t *g, int n, int kind) {
    int i;

    memset(g, 0, sizeof(*g));
    g->kind = kind;
    g->flags = kind == OLYG_KIND_RECORD ? OLYG_FLAG_VERIFIED : 0;
    g->score = 7420;
    g->sampleMsec = OLYG_SAMPLE_MSEC;
    strcpy(g->key, key);
    strcpy(g->name, kind == OLYG_KIND_BOT ? "Sarge" : "^1Run^7ner");
    strcpy(g->date, "2026-12-30 12:00:00");
    g->numSamples = n;
    for (i = 0; i < n; i++) {
        olyGhostSample_t *s = &g->samples[i];

        s->origin[0] = -8000 + i * 120;  // 15 u per sample: 300 u/s
        s->origin[1] = 2048 + (i % 7) * 3;
        s->origin[2] = 24 * 8 + (i % 40 < 10 ? (i % 40) * 30 : 0);
        if (i >= n / 2) {
            s->origin[0] += 400000;  // a teleport: an absolute origin
        }
        s->angles[0] = (unsigned short)(i * 37);
        s->angles[1] = (unsigned short)(16384 + (i / 10) * 100);
        s->legsAnim = (unsigned char)(LEGS_RUN | ((i / 20) & 1 ? ANIM_TOGGLEBIT : 0));
        s->torsoAnim = (unsigned char)TORSO_STAND;
        s->weapon = (unsigned char)(i < n / 3 ? WP_NONE : WP_ROCKET_LAUNCHER);
        s->misc = (unsigned char)((i % 8) | (i % 50 < 3 ? OLYG_MISC_FIRING : 0));
        if (i % 40 == 0) {
            s->numEvents = 1;
            s->events[0] = EV_JUMP;
        }
        if (i % 97 == 5) {
            s->numEvents = 2;
            s->events[0] = EV_FIRE_WEAPON;
            s->events[1] = EV_JUMP_PAD;
            s->eventParms[1] = 3;
        }
    }
}

static void SameGhost(const olyGhost_t *a, const olyGhost_t *b) {
    int i;

    assert(a->kind == b->kind && a->flags == b->flags && a->score == b->score && a->sampleMsec == b->sampleMsec);
    assert(!strcmp(a->key, b->key) && !strcmp(a->name, b->name) && !strcmp(a->date, b->date));
    assert(a->numSamples == b->numSamples);
    for (i = 0; i < a->numSamples; i++) {
        assert(!memcmp(&a->samples[i], &b->samples[i], sizeof(a->samples[i])));
    }
}

// What a decoded ghost must be, whatever the file was.
static void GhostInRange(const olyGhost_t *g) {
    int i, k;

    assert(g->kind == OLYG_KIND_BOT || g->kind == OLYG_KIND_RECORD);
    assert(g->numSamples >= 2 && g->numSamples <= OLYG_MAX_SAMPLES);
    assert(g->sampleMsec >= 10 && g->sampleMsec <= 200);
    assert((g->numSamples - 1) * g->sampleMsec <= OLYG_MAX_MSEC);
    assert(g->key[0] && memchr(g->key, 0, sizeof(g->key)) && memchr(g->name, 0, sizeof(g->name)) &&
           memchr(g->date, 0, sizeof(g->date)));
    for (i = 0; g->name[i]; i++) {
        assert((unsigned char)g->name[i] >= 0x20 && (unsigned char)g->name[i] < 0x7f);
    }
    for (i = 0; i < g->numSamples; i++) {
        const olyGhostSample_t *s = &g->samples[i];

        for (k = 0; k < 3; k++) {
            assert(s->origin[k] > -131072 * 8 && s->origin[k] < 131072 * 8);
        }
        assert((s->legsAnim & ~ANIM_TOGGLEBIT) < MAX_TOTALANIMATIONS);
        assert((s->torsoAnim & ~ANIM_TOGGLEBIT) < MAX_TOTALANIMATIONS);
        assert(s->weapon < WP_NUM_WEAPONS && !(s->misc & ~OLYG_MISC_ALL) && s->numEvents <= OLYG_MAX_EVENTS);
        for (k = 0; k < s->numEvents; k++) {
            assert(OLYG_EventAllowed(s->events[k]));
        }
    }
}

static void FixChecksum(unsigned char *p, int len) {
    unsigned int sum = OLYG_Checksum(p, len);
    int i;

    for (i = 0; i < 4; i++) {
        p[20 + i] = (unsigned char)(sum >> (8 * i));
    }
}

static void TestRoundTrip(void) {
    int len, lenMax, i;

    MakeRun(&ghostA, 600, OLYG_KIND_RECORD);
    len = OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX);
    assert(len > 0 && len <= OLYG_FILE_MAX);
    assert(OLYG_Decode(buf, len, key, &ghostB) == NULL);
    SameGhost(&ghostA, &ghostB);
    assert(OLYG_Decode(buf, len, NULL, &ghostB) == NULL);
    printf("ghost: 600 samples (30 s) in %d bytes\n", len);

    MakeRun(&ghostA, 2, OLYG_KIND_BOT);
    len = OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX);
    assert(len > 0);
    assert(OLYG_Decode(buf, len, key, &ghostB) == NULL);
    SameGhost(&ghostA, &ghostB);

    // the longest run, every sample at its largest (absolute origin, all fields, two events)
    MakeRun(&ghostA, OLYG_MAX_SAMPLES, OLYG_KIND_BOT);
    for (i = 0; i < OLYG_MAX_SAMPLES; i++) {
        olyGhostSample_t *s = &ghostA.samples[i];

        s->origin[0] = (i & 1) ? 900000 : -900000;
        s->angles[0] = (unsigned short)i;
        s->legsAnim = (unsigned char)(i & 1 ? LEGS_JUMP : LEGS_RUN);
        s->torsoAnim = (unsigned char)(i & 1 ? TORSO_ATTACK : TORSO_STAND);
        s->weapon = (unsigned char)(i & 1 ? WP_RAILGUN : WP_GAUNTLET);
        s->misc = (unsigned char)(i & 7);
        s->numEvents = 2;
        s->events[0] = EV_JUMP;
        s->events[1] = EV_FIRE_WEAPON;
    }
    lenMax = OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX);
    assert(lenMax > 0 && lenMax <= OLYG_FILE_MAX);
    assert(OLYG_Decode(buf, lenMax, key, &ghostB) == NULL);
    SameGhost(&ghostA, &ghostB);
    printf("ghost: the longest run, %d samples (%d s), worst case %d bytes (cap %d)\n", OLYG_MAX_SAMPLES,
           OLYG_MAX_MSEC / 1000, lenMax, OLYG_FILE_MAX);

    // a buffer too small: -1, and nothing written past it
    memset(buf, 0xa5, sizeof(buf));
    assert(OLYG_Encode(&ghostA, buf, 1000) == -1);
    for (i = 1000; i < (int)sizeof(buf); i++) {
        assert(buf[i] == 0xa5);
    }
}

static void TestEncodeRefuses(void) {
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.kind = 3;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.numSamples = 1;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    ghostA.numSamples = OLYG_MAX_SAMPLES + 1;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.samples[50].legsAnim = MAX_TOTALANIMATIONS;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.samples[50].numEvents = 1;
    ghostA.samples[50].events[0] = EV_OBITUARY;  // not one a ghost replays
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.samples[50].origin[2] = 131072 * 8;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.name[2] = '\n';
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.key[0] = '\0';
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    MakeRun(&ghostA, 100, OLYG_KIND_BOT);
    ghostA.sampleMsec = 5;
    assert(OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX) == -1);
    printf("ghost: bad runs are not encoded\n");
}

static void TestDecodeRefuses(void) {
    int len, i, bit;

    MakeRun(&ghostA, 300, OLYG_KIND_RECORD);
    len = OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX);
    assert(len > 0);

    // another key, wrong kind or version, a bad magic, trailing bytes
    assert(OLYG_Decode(buf, len, "longjump@*#r3-cpm-0badf00d", &ghostB) != NULL);
    assert(ghostB.numSamples == 0);  // cleared when refused
    memcpy(work, buf, len);
    work[4] = 2;
    FixChecksum(work, len);
    assert(OLYG_Decode(work, len, key, &ghostB) != NULL);
    memcpy(work, buf, len);
    work[0] = 'X';
    FixChecksum(work, len);
    assert(OLYG_Decode(work, len, key, &ghostB) != NULL);
    memcpy(work, buf, len);
    work[len] = 0;
    FixChecksum(work, len + 1);
    assert(OLYG_Decode(work, len + 1, key, &ghostB) != NULL);
    memcpy(work, buf, len);
    work[6] = OLYG_KIND_BOT;  // a bot ghost with the verified flag
    FixChecksum(work, len);
    assert(OLYG_Decode(work, len, key, &ghostB) != NULL);
    memcpy(work, buf, len);
    work[12] = work[13] = work[14] = 0xff;  // score OLY_NO_SCORE
    work[15] = 0x7f;
    FixChecksum(work, len);
    assert(OLYG_Decode(work, len, key, &ghostB) != NULL);
    assert(OLYG_Decode(buf, OLYG_FILE_MAX + 1, key, &ghostB) != NULL);
    assert(OLYG_Decode(NULL, 0, key, &ghostB) != NULL);

    // every truncation
    for (i = 0; i < len; i++) {
        assert(OLYG_Decode(buf, i, key, &ghostB) != NULL);
    }
    // every byte, three ways flipped: the checksum catches each
    for (i = 0; i < len; i++) {
        static const unsigned char flips[] = {0x01, 0x80, 0xff};

        for (bit = 0; bit < 3; bit++) {
            memcpy(work, buf, len);
            work[i] ^= flips[bit];
            assert(OLYG_Decode(work, len, key, &ghostB) != NULL);
        }
    }
    printf("ghost: %d truncations and %d flipped bytes refused\n", len, len * 3);
}

static void TestFuzz(void) {
    int len, iter, ok = 0, refused = 0;

    MakeRun(&ghostA, 400, OLYG_KIND_BOT);
    len = OLYG_Encode(&ghostA, buf, OLYG_FILE_MAX);
    assert(len > 0);
    // changes with the checksum made good: the header and sample parser decide
    for (iter = 0; iter < 200000; iter++) {
        int n = 1 + Rand() % 6, k, l = len;
        const char *why;

        memcpy(work, buf, len);
        for (k = 0; k < n; k++) {
            int pos = (iter & 3) == 0 ? (int)(Rand() % 64) : (int)(Rand() % len);  // often the header

            work[pos] = (unsigned char)Rand();
        }
        if ((iter & 15) == 0) {
            l = OLYG_HEADER_SIZE + (int)(Rand() % len);  // cut short or with garbage after
        }
        FixChecksum(work, l);
        why = OLYG_Decode(work, l, (iter & 1) ? key : NULL, &ghostB);
        if (why) {
            refused++;
            assert(ghostB.numSamples == 0);
        } else {
            ok++;
            GhostInRange(&ghostB);
        }
    }
    // pure garbage, any length
    for (iter = 0; iter < 20000; iter++) {
        int l = (int)(Rand() % 4096), k;

        for (k = 0; k < l; k++) {
            work[k] = (unsigned char)Rand();
        }
        if (l >= 4 && (iter & 1)) {
            memcpy(work, "OQLG", 4);
            work[4] = 1;
            work[5] = 0;
        }
        if (l >= 24 && (iter & 2)) {
            FixChecksum(work, l);
        }
        if (!OLYG_Decode(work, l, NULL, &ghostB)) {
            GhostInRange(&ghostB);
        }
    }
    printf("ghost: fuzz, %d changed files decoded in range, %d refused\n", ok, refused);
    assert(refused > 0);
}

static void TestPath(void) {
    char path[MAX_QPATH], path2[MAX_QPATH], longKey[OLYG_KEY_MAX];
    int i;

    OLYG_Path(key, OLYG_KIND_RECORD, path, sizeof(path));
    assert(!strncmp(path, "olympics/ghosts/longjump-", 25) && strlen(path) == 25 + 16 + 6);
    assert(!strcmp(path + strlen(path) - 6, ".ghost"));
    OLYG_Path(key, OLYG_KIND_BOT, path2, sizeof(path2));
    assert(!strncmp(path, path2, 41) && !strcmp(path2 + 41, "-bot.ghost"));
    OLYG_Path("longjump@*#r3-cpm-0badf00d", OLYG_KIND_RECORD, path2, sizeof(path2));
    assert(strcmp(path, path2));  // another key, another file
    // a key cannot steer the path: only letters and digits of the event name
    OLYG_Path("../../x/..\\evil@*#r1", OLYG_KIND_RECORD, path2, sizeof(path2));
    assert(!strncmp(path2, "olympics/ghosts/xevil-", 22) && !strstr(path2 + 16, "/") && !strstr(path2, ".."));
    for (i = 0; i < OLYG_KEY_MAX - 1; i++) {
        longKey[i] = 'a';
    }
    longKey[i] = '\0';
    OLYG_Path(longKey, OLYG_KIND_BOT, path2, sizeof(path2));
    assert(strlen(path2) < MAX_QPATH && !strncmp(path2, "olympics/ghosts/aaaaaaaaaaaaaaaa-", 33));
    printf("ghost: %s\n", path);
}

int main(void) {
    TestRoundTrip();
    TestEncodeRefuses();
    TestDecodeRefuses();
    TestFuzz();
    TestPath();
    printf("OLYMPICS GHOST REGRESSION OK\n");
    return 0;
}
