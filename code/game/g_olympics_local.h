#ifndef G_OLYMPICS_LOCAL_H
#define G_OLYMPICS_LOCAL_H

// Olympics, inside the game module: what the round code
// (g_gametype_olympics.c), the generic parts (g_oly_generic.c) and the event
// families (g_oly_ev_*.c) share. Nothing outside the Olympics includes it;
// the rest of the game sees g_olympics.h.
//
// An event lives in its family's file: its frame function, its bot pilot (if
// any) and one line in that file's table (olyEventsJump[] and so on). The
// tables are joined at init (OLY_Init), in family order, so adding an event
// touches no other file. See docs/olympics/BACKLOG.md (O-28) for the API.

#include "g_local.h"
#include "g_olympics.h"
#include "g_olympics_marks.h"
#include "g_olympics_fair.h"

#define OLY_MAX_ENTRIES   128
#define OLY_MAX_PLAYLIST  64
#define OLY_MAX_EVENTS    64
#define OLY_STILL_SPEED   5.0f
#define OLY_STILL_TIME    500
#define OLY_RJ_GROUND_GRACE 400
#define OLY_START_RADIUS  64.0f   // how close to a station's start a player must stand
#define OLY_LINE_HEIGHT   128.0f  // a line counts this far above and below its point
#define OLY_MAX_MARKERS   4
#define OLY_MARKER_MODEL  "models/flag3/d_flag3.md3"
#define OLY_LANDMARK_MODEL "models/flag3/r_flag3.md3"  // long jump: where a player landed
#define OLY_JUMP_AIR_TIME 5000    // long jump: longest flight, in ms
#define OLY_CHAT_LINE     72      // visible characters per chat line we print
#define OLY_INTRO_REPRINT 2500    // ms between intro banners: a centre print lasts 3 s (cg_centertime)
#define OLY_BOT_RESET_WAIT 1000   // bots: ms standing still after an attempt before going back to the start
#define OLY_MIN_STATION_LENGTH 64.0f

extern vmCvar_t oly_enable;
extern vmCvar_t oly_playlist;
extern vmCvar_t oly_introTime;
extern vmCvar_t oly_roundTime;
extern vmCvar_t oly_podiumTime;
extern vmCvar_t oly_requireSteamAuth;
extern vmCvar_t oly_minMedalPlayers;
extern vmCvar_t oly_strafeTime;
extern vmCvar_t oly_runUp;
extern vmCvar_t oly_rotation;
extern vmCvar_t oly_practiceTime;
extern vmCvar_t oly_landMarkTime;
extern vmCvar_t oly_botPilot;
extern vmCvar_t oly_botError;
extern vmCvar_t oly_targetSeed;
extern vmCvar_t oly_allowVote;
extern vmCvar_t oly_voteEvents;
extern vmCvar_t oly_voteBots;

// A round: intro (the event's banner; arrivals still play) -> practice (marks
// do not count; arrivals still play) -> competition (arrivals wait for the
// next round) -> podium.
typedef enum {
    OLY_PHASE_IDLE,
    OLY_PHASE_INTRO,
    OLY_PHASE_PRACTICE,
    OLY_PHASE_ACTIVE,
    OLY_PHASE_PODIUM
} olyPhase_t;

// as oly_status prints them and oly_cur publishes them
extern const char *olyPhaseNames[];

// How the competition part of a round is played.
typedef enum {
    OLY_FMT_FREE,   // as many attempts as you like in the time; the best counts
    OLY_FMT_HEATS,  // everyone at once on a countdown, one attempt per heat; the best counts
    OLY_FMT_ELIM    // last one standing; ranked by how long each player lasted
} olyFormat_t;

typedef enum {
    ATT_IDLE,      // waiting for the player to stand still
    ATT_ARMED,     // standing still, ready to start
    ATT_RUNNING,   // attempt under way, on the ground or in the air
    ATT_AIRBORNE,  // long jump: between take-off and landing
    ATT_DONE       // heats: this heat's attempt is over
} olyAttempt_t;

typedef struct {
    olyAttempt_t state;
    int stillSince;
    qboolean wasOnGround;
    int lastGroundTime;
    vec3_t lastGroundOrigin;
    float prevVelZ;
    int teleportBit;
    vec3_t armOrigin;
    vec3_t takeoff;
    float startZ;
    float peak;
    int startTime;
    qboolean leftGround;
    qboolean rocketLift;  // rjhigh: pushed by this attempt's own rocket
    vec3_t prevOrigin;
    int prevCmdTime;
    int raceStartCmd;     // time trial on the map's race course: command time at the start
    float runDist;        // long jump: distance moved since arming
    int hops;             // long jump with a station: landings in the run-up, before the line (O-23)
    qboolean hinted;      // told to go to the start during this stop
    int series;           // platforms: the colour this player is on (earlier ones cleared)
    int platProgress;     // platforms: platforms cleared in that colour this try
    qboolean out;         // elimination: out of this round
    qboolean held;        // heats: lined up and frozen until GO
    qboolean warnedUnverified;
    gentity_t *landMark;  // long jump: where the last attempt landed
    int landMarkEnd;
    qboolean botRun;      // bot pilot, time trial: left the start, running to the finish
    qboolean botDrawn;    // bot pilot: botErr is drawn for this jump
    float botErr;         // bot pilot: this jump's take-off error, in units (O-22)
    qboolean botAimed;    // bot pilot, long jump without a station: way and run-up picked
    float botYaw;         // ... the way to run
    float botRunUp;       // ... and how much run-up (0: no room here)
    float botPitch;       // bot pilot (O-34): the pitch to look at, degrees, down positive; level unless the pilot sets it
    // O-28, the generic parts (g_oly_generic.c); all cleared by OLY_ResetAttempt
    int nextGate;         // courses: the next gate of the station to pass
    int gatesMissed;      // courses: gates passed by on the wrong side or skipped
    int penalty;          // ms added to a timed mark (missed gates, missed targets...)
    int shots;            // aim: shots fired this attempt (a shotgun blast is one)
    int hits;             // aim: shots that hit one of the player's targets
    int targetsDone;      // aim: targets hit, missed or timed out this attempt
    int counter;          // free for the event: a count it keeps during an attempt
    float measure;        // free for the event: a distance, a height, points...
    // O-33
    int team;             // team events: the player's team this round (1..), 0 none; cleared at every intro
    // O-47
    int loginWait;        // level.time before which oly_login is refused (after a wrong password)
} olyClient_t;

struct olyEvent_s;
typedef void (*olyFrameFunc_t)(gentity_t *ent, olyClient_t *oc, qboolean onGround, float hspeed);
// bot pilot: fill the bot's command (forward, jump...) and the yaw to face
typedef void (*olyBotFunc_t)(gentity_t *ent, olyClient_t *oc, usercmd_t *ucmd, float *yaw);
// the rules or the brief as this round plays them (a station, a cvar...), or NULL for the table's
typedef const char *(*olyTextFunc_t)(const struct olyEvent_s *ev);
// the player fired (any weapon); the event decides what it means
typedef void (*olyFiredFunc_t)(gentity_t *ent, olyClient_t *oc);
// a push during an attempt: qtrue when it is part of the attempt (else a foul)
typedef qboolean (*olyPushFunc_t)(gentity_t *targ, olyClient_t *oc, gentity_t *inflictor, gentity_t *attacker);
// O-33: a phase of the event's round starts (intro, practice, competition), after the respawns
typedef void (*olyPhaseFunc_t)(int phase);

typedef enum {
    OLY_STATION_NONE,      // played anywhere
    OLY_STATION_OPTIONAL,  // a station changes the rules (and the records)
    OLY_STATION_REQUIRED,  // skipped on maps without one
    OLY_STATION_COURSE,    // a station, or else the map's race course
    OLY_STATION_SERIES     // platform series from the map's station file
} olyStationNeed_t;

// O-28: what a player has during an attempt. Set at every spawn and every
// new attempt (OLY_ApplyLoadout): weapon and ammo, health and armour, and
// whether self damage and falls cost health. Zero is the old default: the
// event's weapon with infinite ammo, 100 health, no armour, no damage.
typedef struct {
    int weapons;          // more weapons than the event's .weapon, as a bit mask (1 << WP_...)
    int ammo;             // 0: infinite; else this many for each weapon, refilled each attempt
    int health;           // 0: 100
    int armor;
    qboolean selfDamage;  // own rockets, grenades and plasma cost health (refilled each attempt)
    qboolean fallDamage;  // falls cost health (whatever g_dmflags says)
} olyLoadout_t;

// Target callbacks (O-28, targets in g_oly_generic.c). Only the owner's shots
// reach them; a target nobody owns (owner -1) counts for whoever hits it.
typedef struct {
    int weapon;           // WP_*
    float dist;           // hitscan: from the shooter's eye; splash: from the explosion to the target's surface
    vec3_t point;         // where the shot met the target (or exploded)
} olyHit_t;
typedef void (*olyTargetHitFunc_t)(gentity_t *ent, olyClient_t *oc, gentity_t *target, const olyHit_t *hit);
typedef void (*olyTargetFunc_t)(gentity_t *ent, olyClient_t *oc, gentity_t *target);
typedef void (*olyMissFunc_t)(gentity_t *ent, olyClient_t *oc, int weapon);

typedef struct olyEvent_s {
    const char *name;     // playlist and record key name
    const char *category; // rotation alternates categories (oly_rotation "category")
    const char *title;
    const char *brief;    // what to do, one chat line: title + ": " + brief fit OLY_CHAT_LINE
    const char *rules;    // the full rules: what counts and what is a foul (intro banner, oly_rules)
    const char *howto;    // optional: a technique hint, one chat line (banner, oly_rules)
    int version;          // bump when the event's own rules change
    qboolean higherIsBetter;
    qboolean mapScoped;   // false: valid on any map (key uses "*")
    weapon_t weapon;
    const char *unit;
    olyFrameFunc_t frame;
    const char *markName;     // name of the station's second point in oly_place
    olyStationNeed_t station;
    qboolean courseRules;     // teleports, jump pads, water and pushes are part of it (or the frame handles them)
    int decimals;
    olyFormat_t format;
    int heats;                // heats: how many
    int heatTime;             // heats: seconds each heat lasts after GO
    int roundTime;            // seconds of competition, 0: oly_roundTime
    const char *stationName;  // play on another event's station (NULL: its own)
    qboolean startFlag;       // O-34: a flag at the start when there is no markName (where to stand)
    int spawnBack;            // spawn this far behind the start, spread across the line
    qboolean noRecords;       // only the round counts (medals still do)
    // O-28
    olyBotFunc_t bot;         // bot pilot (NULL: bots stand at the start)
    olyTextFunc_t rulesText;  // rules that depend on the round (NULL: .rules, with .heats for "%d" in heats)
    olyTextFunc_t briefText;  // the same for the brief
    olyFiredFunc_t fired;     // the player fired, during practice and competition
    olyPushFunc_t pushOk;     // a push that is part of the attempt (NULL: every push is a foul)
    olyLoadout_t loadout;
    int gatePenalty;          // courses with gates: ms added per missed gate (0: a missed gate is a foul)
    olyTargetHitFunc_t targetHit;     // a target of the player's was hit by the player
    olyTargetFunc_t targetTimeout;    // a target of the player's hid again without being hit
    olyMissFunc_t targetMiss;         // a shot of the player's hit no target
    // O-33
    const char *legs;         // a combined event: its legs, event names separated by spaces, played in a row
    int minPlayers;           // the rotation skips it with fewer players (oly_event still starts it)
    olyPhaseFunc_t phaseStart;  // a phase of its round starts (team events form their teams here)
    // O-38
    const char *physics;      // the rotation picks it only under this oly_physics (NULL: any; oly_event still starts it)
    // O-39
    int view;                 // OLY_VIEW_* (g_olympics_marks.h) for its round (intro, practice, competition; not the
                              // podium): OLY_VIEW_SOLO, each player sees only themselves, their shots and targets, and
                              // a spectator following a player what that player sees (OLY_VIEW_SOLO_PLAYERS: others'
                              // bodies and sounds; OLY_VIEW_SOLO_SHOTS: others' shots). 0: everyone sees everyone
    // O-44
    qboolean lap;             // a closed lap: the finish is at (or just behind) the start, the station's gates are
                              // the checkpoints round it, and coming back behind the start line voids the run only
                              // before the first gate (after it, the far side of the lap is "behind" the start)
    // O-44b
    float slickAccel;         // a slide floor for its round (intro, practice, competition): slick ground accelerates
                              // with this (pmove_SlickAccel) instead of 1, so strafing on it gains speed fast. 0: none
    int slickAccelSpeed;      // ... up to this horizontal speed (pmove_SlickAccelSpeed), then 1 again. 0: no limit;
                              // OLY_SLICK_ROCKET_SPEED: the rocket's speed (g_velocity_rl, O-56)
} olyEvent_t;

// O-56: .slickAccelSpeed for a slide floor that accelerates up to the rocket's speed (OLY_SlickAccelSpeed)
#define OLY_SLICK_ROCKET_SPEED (-1)
int OLY_SlickAccelSpeed(const olyEvent_t *ev);

// The last line of every family table.
#define OLY_EVENTS_END {.name = NULL}

// The family tables (g_oly_ev_*.c), joined in this order at init.
extern const olyEvent_t olyEventsJump[];    // g_oly_ev_jump.c
extern const olyEvent_t olyEventsCourse[];  // g_oly_ev_course.c
extern const olyEvent_t olyEventsArena[];   // g_oly_ev_arena.c
extern const olyEvent_t olyEventsWeapon[];  // g_oly_ev_weapon.c
extern const olyEvent_t olyEventsAim[];     // g_oly_ev_aim.c
extern const olyEvent_t olyEventsTeam[];    // g_oly_ev_team.c

typedef struct {
    qboolean used;
    uint64_t steamId;
    int clientNum;        // -1 once the player has left
    char name[MAX_NETNAME];
    int score;
    int scoreTime;
    int attempts;
    qboolean storable;
    qboolean bot;         // a bot's mark: ranked, but never saved and never a medal
    olyPool_t pool;
    uint64_t recordId;    // the id in that pool: the Steam id, or the cl_guid id
    int team;             // team events: the player's team when the mark was made (0: none)
} olyEntry_t;

typedef struct {
    olyPhase_t phase;
    int phaseEnd;
    int lastCountdown;
    int introReprint;     // intro: when the banner is sent again
    const olyEvent_t *event;
    char key[OLY_KEY_LEN];
    char rulesHash[16];
    int runUp;            // event parameters, fixed for the whole round
    int strafeTime;
    qboolean hasStation;  // the event's station, fixed for the whole round
    olyStation_t station;  // O-49: its targets reshaped for the round (OLY_RoundTargets)
    olyTargetDef_t baseTargets[OLYS_MAX_TARGETS];  // ... the station's own
    unsigned targetSeed;   // O-49: the seed of the round's targets (practice, then competition)
    qboolean useRaceCourse;
    gentity_t *markers[OLY_MAX_MARKERS];
    int numMarkers;
    int markerModel;
    int landMarkModel;
    int activeStart;      // when the competition started
    int heat;             // heats: current heat (1-based), 0 before the first
    qboolean heatRunning; // heats: after GO
    int heatEnd;          // heats: end of the countdown, or of the heat
    int heatCount;        // heats: last countdown number shown
    int ringsDropped;     // elimination: platform rings already dropped
    int aliveAtStart;     // elimination: players when it started
    qboolean heatRestart; // heats: a pause stopped the heat; run it again
    qboolean forcedNoPlayerClip;
    int playlistPos;
    const olyEvent_t *combo;  // O-33: the combined event under way (its legs are the rounds), or NULL
    int comboLeg;             // ... the leg being played (0-based)
    olyEntry_t entries[OLY_MAX_ENTRIES];
    int numEntries;
} olyState_t;

extern olyState_t oly;
extern olyClient_t olyClients[MAX_CLIENTS];

typedef enum { CROSS_NONE, CROSS_HIT, CROSS_MISS } olyCross_t;

// g_gametype_olympics.c: helpers for the events
qboolean OLY_Live(void);
int OLY_UnitsToScore(float units);
void OLY_CenterPrint(int clientNum, const char *msg);
void OLY_Print(int clientNum, const char *msg);
void OLY_ChatLines(const char *msg);
// O-48: phrases for the announcer, to one client or everyone (-1)
void OLY_Announce(int clientNum, const char *phrases);
qboolean OLY_IsPlaying(const gentity_t *ent);
float OLY_Dist2D(const vec3_t a, const vec3_t b);
void OLY_PointDir(const olyPoint_t *pt, vec3_t dir);
float OLY_LineDist(const olyPoint_t *pt, const vec3_t p);
float OLY_LineSide(const olyPoint_t *pt, const vec3_t p);
olyCross_t OLY_CrossLine(const olyPoint_t *pt, float width, const vec3_t a, const vec3_t b, float *frac);
qboolean OLY_AtStart(const gentity_t *ent);
float OLY_StartBack(void);
qboolean OLY_BehindStart(const gentity_t *ent);
qboolean OLY_ReadyToArm(gentity_t *ent, olyClient_t *oc);
void OLY_ClearLandMark(olyClient_t *oc);
void OLY_LandMark(olyClient_t *oc, const vec3_t landing, float yaw);
qboolean OLY_Better(int a, int b);
void OLY_ResetAttempt(olyClient_t *oc);
void OLY_Foul(gentity_t *ent, olyClient_t *oc, const char *reason);
int OLY_RecordMark(gentity_t *ent, olyClient_t *oc, int score, qboolean newAttempt);
int OLY_Result(gentity_t *ent, olyClient_t *oc, int score);
void OLY_AnnounceJump(gentity_t *ent, const char *what, int score, const char *foul);
int OLY_NumAlive(void);
void OLY_Eliminate(gentity_t *ent, olyClient_t *oc);
void OLY_BotBackToStart(gentity_t *ent, olyClient_t *oc);
float OLY_BotErr(gentity_t *ent, olyClient_t *oc, float maxErr, qboolean oneWay);
const olyEvent_t *OLY_FindEvent(const char *name);
// O-53
void OLY_EventKeyNow(const olyEvent_t *ev, char *key, int size);
// O-33
int OLY_EventPB(int clientNum, const olyEvent_t *ev);
const olyEvent_t *OLY_ComboLeg(const olyEvent_t *combo, int leg);
int OLY_ComboNumLegs(const olyEvent_t *combo);
const char *OLY_RoundTitle(void);
// O-40 (g_oly_ev_team.c): athlete i of the combined event under way; NULL past the last
const char *OLY_ComboAthlete(int i, uint64_t *steamId, int *clientNum, int *points);

// O-50, for the chat commands (g_olympics_chat.c) and oly_review (O-53)
int OLY_NumEvents(void);
const olyEvent_t *OLY_EventAt(int i);
qboolean OLY_EventAvailable(const olyEvent_t *ev);
void OLY_EventKey(const olyEvent_t *ev, char *key, int size);
const char *OLY_Rules(const olyEvent_t *ev);
int OLY_ClientStore(int clientNum, uint64_t steamId, uint64_t *id);
const char *OLY_StoreProblem(uint64_t steamId);
qboolean OLY_IsAdmin(const gentity_t *ent);
#define OLY_VOTE_VOID    0  // nothing done (the event cannot be played here, or nothing to skip)
#define OLY_VOTE_STARTED 1  // its round started now
#define OLY_VOTE_QUEUED  2  // it is the next round's event
qboolean OLY_VoteNow(void);
int OLY_VoteApply(const olyEvent_t *ev);
const olyEvent_t *OLY_VoteQueued(void);
void OLY_VoteClearQueued(void);
// g_olympics_chat.c
void OLY_ChatInit(void);
void OLY_ChatFrame(void);
void OLY_ChatClientGone(int clientNum);

// g_oly_generic.c (O-28): loadout, timed courses with gates, targets, measures
//  loadout (the event's .loadout; the core applies it at spawns and between attempts)
void OLY_ApplyLoadout(gentity_t *ent);
void OLY_KeepLoadout(gentity_t *ent, olyClient_t *oc);
qboolean OLY_LoadoutHurts(void);
//  courses: OLY_CourseFrame is a whole timed course (start box, gates, finish)
//  as the time trial plays it; an event's own frame can use the parts
void OLY_CourseFrame(gentity_t *ent, olyClient_t *oc);
int OLY_CourseGates(gentity_t *ent, olyClient_t *oc, const vec3_t from, const vec3_t to);
qboolean OLY_CourseMissedAtFinish(gentity_t *ent, olyClient_t *oc);
//  measures: a time with its penalty, the highest point (oc->peak), accuracy
//  is OLY_Accuracy(oc->hits, oc->shots) and line distance OLY_LineDist
int OLY_TimedMark(const olyClient_t *oc, int msec);
void OLY_TrackPeak(olyClient_t *oc, const vec3_t origin);
//  targets, from the station's "targets"; owner -1: anyone's
gentity_t *OLY_TargetSpawn(int owner, int index, int delay);
void OLY_TargetsSpawnAll(int owner, int delay);
void OLY_TargetHide(gentity_t *target);
void OLY_TargetsClear(int owner);
int OLY_TargetsLeft(int owner);
int OLY_TargetIndex(const gentity_t *target);
int OLY_TargetOwner(const gentity_t *target);
void OLY_TargetsRunFrame(void);
void OLY_TargetsFired(gentity_t *ent, olyClient_t *oc);
void OLY_TargetsExplosion(gentity_t *missile, const vec3_t origin);
//  view (O-39): the solo view of the round; set by the round settings (g_gametype_olympics.c)
void OLY_ViewSet(int view);
int OLY_View(void);
int OLY_ViewHidden(void);
void OLY_ViewFrame(void);
void OLY_ViewReset(void);
void OLY_ViewClientGone(gentity_t *ent);

// g_oly_ev_team.c (O-33): the pentathlon's points, and the teams
void OLY_ComboStart(void);
void OLY_ComboLegResults(const olyEntry_t *ranked, int n);
void OLY_ComboFinalMarks(void);
void OLY_TeamsClear(void);

// g_olympics_fair.c (O-53): flags, run logs, the replay, oly_review
extern vmCvar_t oly_testMarks;
extern vmCvar_t oly_testFlag;
extern vmCvar_t oly_runLogs;
void OLYF_RegisterCvars(void);
void OLYF_UpdateCvars(void);
void OLYF_Init(void);
void OLYF_ClientGone(int clientNum);
void OLYF_RunFrame(void);
int OLYF_MarkFlags(int clientNum, olyPool_t pool, int score, float stationLength);
void OLYF_SaveRun(int clientNum, olyPool_t pool, uint64_t id, const char *key, int score, int flags);
void OLYF_ReviewCommand(int clientNum);

#endif
