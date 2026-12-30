#ifndef G_OLYMPICS_GHOST_H
#define G_OLYMPICS_GHOST_H

// O-52, ghost replays: a run recorded on the server, sample by sample, and
// played back as a see-through player during the practice of its event.
//
// g_olympics_ghostfile.c: the ghost file, encoded and decoded. It needs no
// engine call (the records regression links it alone and fuzzes it).
// g_olympics_ghost.c: recording, the files on disk, and the playback entity.
//
// File: olympics/ghosts/<event>-<hash of the key>.ghost (the record holder's
//       run) and <event>-<hash>-bot.ghost (a bot's demo run). The key is the
//       records' key (event@map#rules-physics-hash), kept whole in the file:
//       a file whose key differs is not the event's, whatever its name says.
//
// Layout, little endian:
//   0  "OQLG"                 magic
//   4  u16 version            OLYG_VERSION
//   6  u8  kind               OLYG_KIND_*
//   7  u8  flags              OLYG_FLAG_*
//   8  u16 sampleMsec         time between two samples
//  10  u16 numSamples         2 .. OLYG_MAX_SAMPLES
//  12  i32 score              the run's mark, in the event's score units
//  16  u32 dataLen            bytes of sample data after the strings
//  20  u32 checksum           FNV-1a over every byte but these four
//  24  u8 len + key, u8 len + name, u8 len + date (printable ASCII)
//  ..  samples: a flags byte (OLYG_S_*), then the fields it says, in order:
//      origin (3 x i16 change from the last sample, or with OLYG_S_ABS
//      3 x i32), in 1/8 units; pitch and yaw (2 x u16, ANGLE2SHORT); legs and
//      torso animation; weapon; misc (movement direction, firing); events
//      (a count, 1 or 2, then event and parameter bytes). A field that is
//      not there is as in the last sample; the first sample has them all.

#define OLYG_VERSION      1
#define OLYG_HEADER_SIZE  24
#define OLYG_SAMPLE_MSEC  50     // 20 samples a second
#define OLYG_MAX_MSEC     120000 // the longest run kept: two minutes
#define OLYG_MAX_SAMPLES  (OLYG_MAX_MSEC / OLYG_SAMPLE_MSEC + 1)
#define OLYG_FILE_MAX     65536  // a ghost file is never larger
#define OLYG_MAX_EVENTS   2      // events kept per sample
#define OLYG_KEY_MAX      128    // OLY_KEY_LEN
#define OLYG_NAME_MAX     36     // MAX_NETNAME
#define OLYG_DATE_MAX     24

typedef enum {
    OLYG_KIND_BOT = 1,     // a bot's demo run (never a record)
    OLYG_KIND_RECORD = 2   // the server record's run
} olyGhostKind_t;

#define OLYG_FLAG_VERIFIED 0x01  // record: the verified pool's (else the unverified pool's)
#define OLYG_FLAGS_ALL     OLYG_FLAG_VERIFIED

// the flags byte of a sample
#define OLYG_S_ABS     0x01  // origin as absolute i32 (else i16 changes)
#define OLYG_S_ANGLES  0x02
#define OLYG_S_LEGS    0x04
#define OLYG_S_TORSO   0x08
#define OLYG_S_WEAPON  0x10
#define OLYG_S_MISC    0x20
#define OLYG_S_EVENTS  0x40
#define OLYG_S_ALL     0x7f  // 0x80 is never set

#define OLYG_MISC_DIR    0x07  // movementDir, 0..7
#define OLYG_MISC_FIRING 0x08  // EF_FIRING (the lightning gun's beam)
#define OLYG_MISC_ALL    0x0f

typedef struct {
    int origin[3];             // 1/8 units
    unsigned short angles[2];  // pitch, yaw (ANGLE2SHORT)
    unsigned char legsAnim, torsoAnim;  // with ANIM_TOGGLEBIT
    unsigned char weapon;
    unsigned char misc;        // OLYG_MISC_*
    unsigned char numEvents;
    unsigned char events[OLYG_MAX_EVENTS];
    unsigned char eventParms[OLYG_MAX_EVENTS];
} olyGhostSample_t;

typedef struct {
    int kind;                  // OLYG_KIND_*
    int flags;                 // OLYG_FLAG_*
    int score;
    int sampleMsec;
    char key[OLYG_KEY_MAX];
    char name[OLYG_NAME_MAX];
    char date[OLYG_DATE_MAX];
    int numSamples;
    olyGhostSample_t samples[OLYG_MAX_SAMPLES];
} olyGhost_t;

// g_olympics_ghostfile.c
// The events a ghost replays (a jump, a shot, a jump pad): the rest stay out
// of the file, and a file with another one is refused.
int OLYG_EventAllowed(int event);
// Encodes g into out; the bytes written, or -1 when g is bad or it does not fit.
int OLYG_Encode(const olyGhost_t *g, unsigned char *out, int size);
// Decodes a file. NULL when it is good (g filled in), else why it is refused
// (g is then cleared). expectKey: the key it must have (NULL: any).
const char *OLYG_Decode(const unsigned char *data, int len, const char *expectKey, olyGhost_t *g);
// The file name for a key: olympics/ghosts/<event>-<hash>[-bot].ghost.
void OLYG_Path(const char *key, int kind, char *out, int size);
// The checksum of the format (FNV-1a, 32 bits), for the regression.
unsigned int OLYG_Checksum(const unsigned char *data, int len);

// g_olympics_ghost.c (the game module; g_local.h comes first)
#ifdef G_OLYMPICS_LOCAL_H
extern vmCvar_t oly_ghost;  // 0 no ghost, 1 intro and practice (default), 2 also the competition (a pacer)
void OLYG_RegisterCvars(void);
void OLYG_Init(void);
void OLYG_Shutdown(void);
void OLYG_Frame(void);  // after the round's phases, every server frame
// a mark was made (OLY_RecordMark); recordPool: the pool where it is now the
// server record (OLY_POOL_VERIFIED, OLY_POOL_UNVERIFIED), else -1
void OLYG_Mark(gentity_t *ent, int score, int recordPool);
void OLYG_ClientGone(int clientNum);
qboolean OLYG_ConsoleCommand(const char *cmd);  // oly_ghost_clear, oly_ghost_status
void OLYG_AdminClear(int clientNum, const char *arg);
#endif

#endif
