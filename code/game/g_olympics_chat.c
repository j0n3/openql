// O-50: the Olympics chat commands. A player says "!h", "!events",
// "!vote longjump", "!yes", "!top sprint"... in say or say_team.
//
// Chat is hostile input. The line goes through OLYC_Parse
// (g_olympics_chatparse.c), which hands back only values from static tables:
// a command, an index into the event table, a page number 1..20. Nothing the
// player typed is printed, logged, formatted or executed: replies and log
// lines use the table's names. A line that is not a command of the table is
// ordinary chat and goes on as before; a command (well formed or not) is
// swallowed, so commands do not spam the chat.
//
// Every reply goes to the asking client only, as one print command of at most
// OLYC_REPLY_MAX characters (long lists are paged), and each client may run
// OLYC_BURST commands at once, then one every OLYC_REFILL ms: a client
// spamming commands gets at most one reliable command per command it is
// allowed, well under the engine's reliable buffer. Only votes print to
// everyone: when one is called and when it ends (at most one vote at a time,
// OLYC_VOTE_GAP between votes, OLYC_CALL_WAIT between one player's calls).
//
// A vote can only choose the event of a round (OLY_VoteApply): it starts now
// in an intro or a practice, when no mark counts yet, else it is the next
// round's. It cannot touch marks, records, cvars, the map or anyone's slot.

#include "g_olympics_local.h"
#include "g_olympics_chatparse.h"

#define OLYC_BURST       3       // commands a client may run at once
#define OLYC_REFILL      2000    // ms for one more
#define OLYC_VOTE_TIME   20000   // ms a vote is open
#define OLYC_CALL_WAIT   60000   // ms between two votes called by one player
#define OLYC_VOTE_GAP    30000   // ms after a vote ends before the next one
#define OLYC_REPLY_MAX   900     // characters in one reply (one print command)
#define OLYC_PAGE_LINES  8       // lines a page of a list shows
#define OLYC_NAME_CHARS  20      // visible characters of a player name we print

typedef struct {
    qboolean seen;     // the bucket below is set
    int tokens;
    int refillTime;
    int slowNotice;    // level.time until which "slow down" is not said again
    int nextCall;      // level.time before which this client calls no vote
    int ballot;        // the current vote: 1 yes, -1 no, 0 not voted
} olyChatClient_t;

static olyChatClient_t olyChatClients[MAX_CLIENTS];

static struct {
    qboolean active;
    const olyEvent_t *ev;  // NULL: "!vote next"
    qboolean now;          // when called, it would start at once
    int caller;
    int endTime;
    int nextVote;          // level.time before which no vote is called
} olyVote;

void OLY_ChatInit(void) {
    Com_Memset(olyChatClients, 0, sizeof(olyChatClients));
    Com_Memset(&olyVote, 0, sizeof(olyVote));
}

/*
==============================================================================
Output: one print to one client, its size capped
==============================================================================
*/

// Appends src to out (size bytes), keeping only what a print command can
// carry: no quotes (they would end the command's string), no backslashes, no
// control characters but '\n'. A cut never splits a UTF-8 character.
static void OLYC_Append(char *out, int size, const char *src) {
    int n = (int)strlen(out);

    for (; *src && n < size - 1; src++) {
        unsigned char c = (unsigned char)*src;

        if (c == '"') {
            c = '\'';
        } else if (c == '\\' || (c < ' ' && c != '\n') || c == 0x7f) {
            continue;
        }
        out[n++] = (char)c;
    }
    if (*src && n > 0) {
        // cut: back off to the start of the last character
        while (n > 0 && ((unsigned char)out[n - 1] & 0xc0) == 0x80) {
            n--;
        }
        if (n > 0 && (unsigned char)out[n - 1] >= 0xc0) {
            n--;
        }
    }
    out[n] = '\0';
}

static void OLYC_Reply(int clientNum, const char *text) {
    char buf[OLYC_REPLY_MAX + 1];
    int n;

    buf[0] = '\0';
    OLYC_Append(buf, sizeof(buf), text);
    n = (int)strlen(buf);
    while (n > 0 && buf[n - 1] == '\n') {
        buf[--n] = '\0';
    }
    trap_SendServerCommand(clientNum, va("print \"%s\n\"", buf));
}

// A player name as we print it: printable characters (colour codes kept, the
// rest as OLYC_Append), at most OLYC_NAME_CHARS visible, white after.
static const char *OLYC_Name(const char *name) {
    static char out[4][MAX_NETNAME * 2 + 8];
    static int which;
    char *o = out[which++ & 3];
    int n = 0, visible = 0;

    for (; *name && n < MAX_NETNAME * 2; name++) {
        unsigned char c = (unsigned char)*name;

        if (c < ' ' || c == 0x7f || c == '"' || c == '\\' || c == '%' || c == ';') {
            continue;
        }
        if (Q_IsColorString(name)) {
            o[n++] = (char)c;
            o[n++] = name[1];
            name++;
            continue;
        }
        if ((c & 0xc0) != 0x80 && ++visible > OLYC_NAME_CHARS) {
            break;
        }
        o[n++] = (char)c;
    }
    o[n] = '\0';
    if (!visible) {
        Q_strncpyz(o, "?", MAX_NETNAME);
    }
    Q_strcat(o, MAX_NETNAME * 2 + 8, "^7");
    return o;
}

// Adds a line to a reply being built; qfalse when it no longer fits.
static qboolean OLYC_Line(char *out, int size, const char *line) {
    if ((int)(strlen(out) + strlen(line) + 2) >= size) {
        return qfalse;
    }
    if (out[0]) {
        Q_strcat(out, size, "\n");
    }
    Q_strcat(out, size, line);
    return qtrue;
}

/*
==============================================================================
Rate, voters, what may be voted
==============================================================================
*/

// One more command for this client, or qfalse (a token bucket on level.time).
static qboolean OLYC_Allow(int clientNum) {
    olyChatClient_t *cc = &olyChatClients[clientNum];

    if (!cc->seen || level.time < cc->refillTime) {
        cc->seen = qtrue;
        cc->tokens = OLYC_BURST;
        cc->refillTime = level.time;
    }
    while (cc->tokens < OLYC_BURST && level.time - cc->refillTime >= OLYC_REFILL) {
        cc->tokens++;
        cc->refillTime += OLYC_REFILL;
    }
    if (cc->tokens >= OLYC_BURST) {
        cc->refillTime = level.time;
    }
    if (cc->tokens <= 0) {
        return qfalse;
    }
    cc->tokens--;
    return qtrue;
}

// A client who votes and counts: in the game (playing or watching), not a bot
// (unless oly_voteBots, for tests).
static qboolean OLYC_Voter(int clientNum) {
    const gentity_t *e = &g_entities[clientNum];

    if (clientNum < 0 || clientNum >= level.maxclients || !e->inuse || !e->client ||
        e->client->pers.connected != CON_CONNECTED) {
        return qfalse;
    }
    return !(e->r.svFlags & SVF_BOT) || oly_voteBots.integer;
}

// oly_voteEvents: "all" (or empty), or the names of the events open to votes
static qboolean OLYC_Votable(const olyEvent_t *ev) {
    char list[MAX_CVAR_VALUE_STRING];
    char *p, *tok;

    Q_strncpyz(list, oly_voteEvents.string, sizeof(list));
    Q_strlwr(list);
    for (p = list; *p; p++) {
        if (*p == ',' || *p == '\t') {
            *p = ' ';
        }
    }
    p = list;
    while (*p == ' ') {
        p++;
    }
    if (!*p || !Q_stricmp(p, "all")) {
        return qtrue;
    }
    for (tok = strtok(p, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "all") || !strcmp(tok, ev->name)) {
            return qtrue;
        }
    }
    return qfalse;
}

// the event table's names for the parser
static int OLYC_EventNames(const char **names) {
    int i, n = OLY_NumEvents();

    if (n > OLY_MAX_EVENTS) {
        n = OLY_MAX_EVENTS;
    }
    for (i = 0; i < n; i++) {
        names[i] = OLY_EventAt(i)->name;
    }
    return n;
}

/*
==============================================================================
Votes
==============================================================================
*/

static const char *OLYC_VoteWhat(const olyEvent_t *ev) {
    return ev ? ev->title : "skip to the next event";
}

static void OLYC_VoteTally(int *yes, int *no, int *voters) {
    int i;

    *yes = *no = *voters = 0;
    for (i = 0; i < level.maxclients; i++) {
        if (!OLYC_Voter(i)) {
            continue;
        }
        (*voters)++;
        if (olyChatClients[i].ballot > 0) {
            (*yes)++;
        } else if (olyChatClients[i].ballot < 0) {
            (*no)++;
        }
    }
}

static void OLYC_VoteEnd(qboolean passed, const char *why) {
    const olyEvent_t *ev = olyVote.ev;
    int yes, no, voters, i;

    OLYC_VoteTally(&yes, &no, &voters);
    olyVote.active = qfalse;
    olyVote.nextVote = level.time + OLYC_VOTE_GAP;
    for (i = 0; i < MAX_CLIENTS; i++) {
        olyChatClients[i].ballot = 0;
    }
    if (!passed) {
        G_LogPrintf("OlyVote: failed %s (%s, %d yes, %d no of %d)\n", ev ? ev->name : "next", why, yes, no, voters);
        OLY_ChatLines(va("^3Vote failed^7 (%s): %s.", why, OLYC_VoteWhat(ev)));
        return;
    }
    switch (OLY_VoteApply(ev)) {
    case OLY_VOTE_STARTED:
        G_LogPrintf("OlyVote: passed %s now (%d yes, %d no of %d)\n", ev ? ev->name : "next", yes, no, voters);
        OLY_ChatLines(va("^3Vote passed:^7 %s, now.", ev ? ev->title : "the next event"));
        break;
    case OLY_VOTE_QUEUED:
        G_LogPrintf("OlyVote: passed %s next round (%d yes, %d no of %d)\n", ev->name, yes, no, voters);
        OLY_ChatLines(va("^3Vote passed:^7 %s is the next round's event.", ev->title));
        break;
    default:
        G_LogPrintf("OlyVote: passed %s, too late (%d yes, %d no of %d)\n", ev ? ev->name : "next", yes, no, voters);
        OLY_ChatLines("^3Vote passed^7, but the competition has started: nothing to skip.");
        break;
    }
}

// A strict majority of the voters decides; a vote no majority can pass fails at once.
static void OLYC_VoteCheck(void) {
    int yes, no, voters;

    if (!olyVote.active) {
        return;
    }
    OLYC_VoteTally(&yes, &no, &voters);
    if (voters > 0 && yes * 2 > voters) {
        OLYC_VoteEnd(qtrue, "");
    } else if (voters <= 0 || no * 2 >= voters) {
        OLYC_VoteEnd(qfalse, "majority against");
    } else if (level.time >= olyVote.endTime) {
        OLYC_VoteEnd(qfalse, "time up");
    }
}

void OLY_ChatFrame(void) {
    if (olyVote.active && (level.intermissionTime || level.intermissionQueued)) {
        olyVote.active = qfalse;  // the map is ending: the vote goes with it
        G_LogPrintf("OlyVote: dropped, intermission\n");
        return;
    }
    OLYC_VoteCheck();
}

void OLY_ChatClientGone(int clientNum) {
    if (clientNum < 0 || clientNum >= MAX_CLIENTS) {
        return;
    }
    Com_Memset(&olyChatClients[clientNum], 0, sizeof(olyChatClients[clientNum]));
    // the slot no longer counts: the next frame's check sees it
}

static void OLYC_Vote(gentity_t *ent, const olyChatReq_t *req) {
    int clientNum = ent - g_entities;
    olyChatClient_t *cc = &olyChatClients[clientNum];
    const olyEvent_t *ev = req->event >= 0 ? OLY_EventAt(req->event) : NULL;

    if (!req->next && !ev) {
        // no argument: how the vote stands
        if (olyVote.active) {
            int yes, no, voters;

            OLYC_VoteTally(&yes, &no, &voters);
            OLYC_Reply(clientNum, va("Vote: %s (%s). %d yes, %d no of %d; %d s left. Say !yes or !no.",
                                     OLYC_VoteWhat(olyVote.ev), olyVote.now ? "now" : "next round", yes, no, voters,
                                     (olyVote.endTime - level.time + 999) / 1000));
        } else {
            OLYC_Reply(clientNum, va("!vote <event> plays it (now in an intro or practice, else next round); "
                                     "!vote next skips the event in its intro or practice. !events lists them.%s",
                                     OLY_VoteQueued() ? va(" Next round (voted): %s.", OLY_VoteQueued()->title) : ""));
        }
        return;
    }
    if (!oly_allowVote.integer) {
        OLYC_Reply(clientNum, "Votes are off on this server (oly_allowVote).");
        return;
    }
    if (!OLYC_Voter(clientNum)) {
        OLYC_Reply(clientNum, "Bots do not vote.");
        return;
    }
    if (level.intermissionTime || level.intermissionQueued) {
        OLYC_Reply(clientNum, "No votes during the intermission.");
        return;
    }
    if (olyVote.active) {
        OLYC_Reply(clientNum, "A vote is under way: !yes or !no.");
        return;
    }
    if (level.time < olyVote.nextVote) {
        OLYC_Reply(clientNum, va("The next vote can start in %d s.", (olyVote.nextVote - level.time + 999) / 1000));
        return;
    }
    if (cc->nextCall && level.time < cc->nextCall) {
        OLYC_Reply(clientNum, va("You can call another vote in %d s.", (cc->nextCall - level.time + 999) / 1000));
        return;
    }
    if (req->next) {
        if (!OLY_VoteNow()) {
            OLYC_Reply(clientNum, "!vote next skips an event in its intro or practice only (not the competition, "
                                  "not a combined event).");
            return;
        }
    } else {
        if (!OLY_EventAvailable(ev)) {
            OLYC_Reply(clientNum, va("%s cannot be played on this map. !events lists the ones that can.", ev->title));
            return;
        }
        if (!OLYC_Votable(ev)) {
            OLYC_Reply(clientNum, va("%s is not open to votes here (oly_voteEvents).", ev->title));
            return;
        }
        if ((ev == oly.event || ev == oly.combo) && oly.phase != OLY_PHASE_IDLE && oly.phase != OLY_PHASE_PODIUM) {
            OLYC_Reply(clientNum, va("%s is being played now.", ev->title));
            return;
        }
        if (ev == OLY_VoteQueued()) {
            OLYC_Reply(clientNum, va("%s is already the next round's event.", ev->title));
            return;
        }
    }

    Com_Memset(&olyVote, 0, sizeof(olyVote));
    olyVote.active = qtrue;
    olyVote.ev = ev;
    olyVote.now = OLY_VoteNow();
    olyVote.caller = clientNum;
    olyVote.endTime = level.time + OLYC_VOTE_TIME;
    {
        int i;

        for (i = 0; i < MAX_CLIENTS; i++) {
            olyChatClients[i].ballot = 0;
        }
    }
    cc->ballot = 1;  // the caller votes yes
    cc->nextCall = level.time + OLYC_CALL_WAIT;
    G_LogPrintf("OlyVote: %d called %s (%s)\n", clientNum, ev ? ev->name : "next", olyVote.now ? "now" : "next round");
    OLY_ChatLines(va("^3Vote:^7 %s wants %s%s. Say ^2!yes^7 or ^1!no^7 (%d s).", OLYC_Name(ent->client->pers.netname),
                     ev ? ev->title : "to skip to the next event", ev ? (olyVote.now ? ", now" : " next round") : "",
                     OLYC_VOTE_TIME / 1000));
    OLYC_VoteCheck();
}

static void OLYC_Ballot(gentity_t *ent, int ballot) {
    int clientNum = ent - g_entities;

    if (!olyVote.active) {
        OLYC_Reply(clientNum, "No vote under way. !vote <event> calls one.");
        return;
    }
    if (!OLYC_Voter(clientNum)) {
        OLYC_Reply(clientNum, "Bots do not vote.");
        return;
    }
    if (olyChatClients[clientNum].ballot == ballot) {
        OLYC_Reply(clientNum, "You have voted already.");
        return;
    }
    olyChatClients[clientNum].ballot = ballot;
    G_LogPrintf("OlyVote: %d votes %s\n", clientNum, ballot > 0 ? "yes" : "no");
    OLYC_Reply(clientNum, ballot > 0 ? "You voted yes." : "You voted no.");
    OLYC_VoteCheck();
}

static void OLYC_Veto(gentity_t *ent) {
    int clientNum = ent - g_entities;

    if (!OLY_IsAdmin(ent)) {
        OLYC_Reply(clientNum, "Only admins can veto.");
        return;
    }
    if (!olyVote.active && !OLY_VoteQueued()) {
        OLYC_Reply(clientNum, "Nothing to veto: no vote, no voted event.");
        return;
    }
    if (olyVote.active) {
        int i;

        olyVote.active = qfalse;
        olyVote.nextVote = level.time + OLYC_VOTE_GAP;
        for (i = 0; i < MAX_CLIENTS; i++) {
            olyChatClients[i].ballot = 0;
        }
    }
    OLY_VoteClearQueued();
    G_LogPrintf("OlyVote: vetoed by %d\n", clientNum);
    OLY_ChatLines("^3Vote vetoed^7 by an admin.");
}

/*
==============================================================================
Information: help, events, rules, tops, bests, medals, stats
==============================================================================
*/

static const char *const olyChatHelp[] = {
    "^3Olympics chat commands^7 (page 1/2, !h 2 for votes):\n"
    "  ^3!events^7 the events on this map    ^3!rules^7 [event] how it is scored\n"
    "  ^3!top^7 [event] server top 10          ^3!records^7 each event's record\n"
    "  ^3!pb^7 [event] your bests              ^3!medals^7 the medal table\n"
    "  ^3!stats^7 your medals and marks        ^3!vote^7 <event> / ^3!vote next^7, ^3!yes^7, ^3!no^7",
    "^3Votes^7 (page 2/2): ^3!vote <event>^7 picks the event; in an intro or practice it starts at once, "
    "else it is the next round's. ^3!vote next^7 skips the event in its intro or practice. A vote is open 20 s "
    "and passes with more than half of the people on the server (players and spectators; bots do not vote). "
    "One vote at a time, 30 s between votes, 60 s between your calls. Votes only pick events. Lists take a page: "
    "!events 2, !records 2, !pb 2.",
};

static void OLYC_Help(int clientNum, int page) {
    int n = (int)ARRAY_LEN(olyChatHelp);

    if (page > n) {
        page = n;
    }
    OLYC_Reply(clientNum, olyChatHelp[page - 1]);
}

// Sends page `page` of lines (separated by '\n') under a title.
static void OLYC_Paged(int clientNum, const char *title, const char *lines, int page) {
    char out[OLYC_REPLY_MAX + 1];
    char line[256];
    int total = 0, i = 0, pages;
    const char *p;

    for (p = lines; *p; p++) {
        total += (*p == '\n');
    }
    if (lines[0] && lines[strlen(lines) - 1] != '\n') {
        total++;
    }
    pages = total ? (total + OLYC_PAGE_LINES - 1) / OLYC_PAGE_LINES : 1;
    if (page > pages) {
        page = pages;
    }
    out[0] = '\0';
    OLYC_Line(out, sizeof(out), va("%s%s", title, pages > 1 ? va(" (page %d/%d)", page, pages) : ""));
    for (p = lines; *p && i < page * OLYC_PAGE_LINES;) {
        const char *end = strchr(p, '\n');
        int n = end ? (int)(end - p) : (int)strlen(p);

        if (i >= (page - 1) * OLYC_PAGE_LINES) {
            Q_strncpyz(line, p, n + 1 < (int)sizeof(line) ? n + 1 : (int)sizeof(line));
            if (!OLYC_Line(out, sizeof(out), va("  %s", line))) {
                break;
            }
        }
        i++;
        p += n + (end ? 1 : 0);
    }
    if (!total) {
        OLYC_Line(out, sizeof(out), "  (none)");
    }
    OLYC_Reply(clientNum, out);
}

static void OLYC_Events(int clientNum, int page) {
    char names[2048], text[2048];
    int i, n = OLY_NumEvents();

    names[0] = '\0';
    for (i = 0; i < n; i++) {
        const olyEvent_t *ev = OLY_EventAt(i);

        if (OLY_EventAvailable(ev)) {
            Q_strcat(names, sizeof(names), va("%s%s%s", names[0] ? " " : "", ev->name,
                                              OLYC_Votable(ev) ? "" : "(no vote)"));
        }
    }
    OLY_WrapText(names, OLY_CHAT_LINE, text, sizeof(text));
    OLYC_Paged(clientNum, "Events on this map (!rules <event>, !vote <event>):", text, page);
}

static void OLYC_Rules(int clientNum, const olyEvent_t *ev) {
    char rules[512], text[1024];

    if (!ev) {
        OLYC_Reply(clientNum, "No event now: !rules <event> (!events lists them).");
        return;
    }
    if (ev == oly.event) {
        Q_strncpyz(rules, OLY_Rules(ev), sizeof(rules));
    } else if (ev->format == OLY_FMT_HEATS) {
        Com_sprintf(rules, sizeof(rules), ev->rules, ev->heats);  // the table's own text: "%d" heats
    } else {
        Q_strncpyz(rules, ev->rules, sizeof(rules));
    }
    OLY_WrapText(va("^3%s:^7 %s", ev->title, rules), OLY_CHAT_LINE, text, sizeof(text));
    if (ev->howto) {
        Q_strcat(text, sizeof(text), va("\n^5How:^7 %s", ev->howto));
    }
    OLYC_Reply(clientNum, text);
}

// An event with records of its own (not a combined event, not one where only the round counts).
static qboolean OLYC_HasRecords(const olyEvent_t *ev) {
    return ev && !ev->legs && !ev->noRecords;
}

static void OLYC_Top(int clientNum, const olyEvent_t *ev) {
    char key[OLY_KEY_LEN], out[OLYC_REPLY_MAX + 1];
    const olyRecord_t *recs;
    int pool, count, i;

    if (!ev) {
        OLYC_Reply(clientNum, "No event now: !top <event> (!events lists them).");
        return;
    }
    if (!OLYC_HasRecords(ev)) {
        OLYC_Reply(clientNum, va("%s keeps no records: only the round counts.", ev->title));
        return;
    }
    OLY_EventKey(ev, key, sizeof(key));
    out[0] = '\0';
    for (pool = 0; pool < OLY_NUM_POOLS; pool++) {
        count = OLYR_Board((olyPool_t)pool, key, &recs);
        if (pool != OLY_POOL_VERIFIED && !count) {
            continue;
        }
        if (pool != OLY_POOL_VERIFIED && count > 3) {
            count = 3;  // the others' pools: their best three
        }
        OLYC_Line(out, sizeof(out), va("^3Top %d, %s%s:^7", pool == OLY_POOL_VERIFIED ? OLYR_TOP : count, ev->title,
                                       pool == OLY_POOL_UNVERIFIED ? ", unverified" :
                                       pool == OLY_POOL_GUID ? ", no Steam id" : ""));
        if (!count) {
            OLYC_Line(out, sizeof(out), "  (no marks yet)");
        }
        for (i = 0; i < count; i++) {
            OLYC_Line(out, sizeof(out), va("  %2d. %s  %s  %.10s", i + 1, OLYC_Name(recs[i].name),
                                           OLY_FormatScore(ev->name, recs[i].score), recs[i].date));
        }
    }
    OLYC_Reply(clientNum, out);
}

static void OLYC_Records(int clientNum, int page) {
    char key[OLY_KEY_LEN], lines[8192];
    const olyRecord_t *recs;
    int i, n = OLY_NumEvents();

    lines[0] = '\0';
    for (i = 0; i < n; i++) {
        const olyEvent_t *ev = OLY_EventAt(i);

        if (!OLYC_HasRecords(ev) || !OLY_EventAvailable(ev)) {
            continue;
        }
        OLY_EventKey(ev, key, sizeof(key));
        if (OLYR_Board(OLY_POOL_VERIFIED, key, &recs) > 0) {
            Q_strcat(lines, sizeof(lines), va("%s: ^3%s^7 %s\n", ev->title, OLY_FormatScore(ev->name, recs[0].score),
                                              OLYC_Name(recs[0].name)));
        }
    }
    OLYC_Paged(clientNum, "^3Server records^7 on this map:", lines, page);
}

static void OLYC_PB(gentity_t *ent, const olyChatReq_t *req) {
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum), id;
    int pool = OLY_ClientStore(clientNum, steamId, &id);
    char lines[8192];
    int i, n = OLY_NumEvents();

    if (pool < 0) {
        OLYC_Reply(clientNum, va("No personal bests: %s", OLY_StoreProblem(steamId)));
        return;
    }
    lines[0] = '\0';
    for (i = 0; i < n; i++) {
        const olyEvent_t *ev = OLY_EventAt(i);
        char key[OLY_KEY_LEN];
        int score;

        if (req->event >= 0 && i != req->event) {
            continue;
        }
        if (!OLYC_HasRecords(ev) || !OLY_EventAvailable(ev)) {
            continue;
        }
        OLY_EventKey(ev, key, sizeof(key));
        if (OLYR_PersonalBest((olyPool_t)pool, id, key, &score)) {
            Q_strcat(lines, sizeof(lines), va("%s: ^3%s^7\n", ev->title, OLY_FormatScore(ev->name, score)));
        } else if (req->event >= 0) {
            Q_strcat(lines, sizeof(lines), va("%s: no mark yet\n", ev->title));
        }
    }
    OLYC_Paged(clientNum, "^3Your personal bests^7 on this map:", lines, req->page);
}

static void OLYC_Medals(gentity_t *ent) {
    int clientNum = ent - g_entities;
    char out[OLYC_REPLY_MAX + 1];
    const olyMedalRow_t *rows;
    int count = OLYR_MedalTable(OLY_POOL_VERIFIED, &rows), i;

    out[0] = '\0';
    OLYC_Line(out, sizeof(out), "^3Medal table^7 (gold, silver, bronze; verified Steam ids):");
    if (!count) {
        OLYC_Line(out, sizeof(out), "  (no medals yet)");
    }
    for (i = 0; i < count; i++) {
        OLYC_Line(out, sizeof(out), va("  %2d. %s  ^3%d^7 / %d / %d", i + 1, OLYC_Name(rows[i].name), rows[i].gold,
                                       rows[i].silver, rows[i].bronze));
    }
    OLYC_Reply(clientNum, out);
}

static void OLYC_Stats(gentity_t *ent) {
    int clientNum = ent - g_entities;
    uint64_t steamId = trap_GetSteamID(clientNum), id;
    int pool = OLY_ClientStore(clientNum, steamId, &id);
    olyStats_t st;
    int i, n = OLY_NumEvents(), held = 0;

    if (pool < 0) {
        OLYC_Reply(clientNum, va("No stats: %s", OLY_StoreProblem(steamId)));
        return;
    }
    if (!OLYR_Stats((olyPool_t)pool, id, &st)) {
        OLYC_Reply(clientNum, "No stats yet: your marks and medals are saved from your first one.");
        return;
    }
    for (i = 0; i < n; i++) {
        const olyEvent_t *ev = OLY_EventAt(i);
        const olyRecord_t *recs;
        char key[OLY_KEY_LEN];

        if (!OLYC_HasRecords(ev) || !OLY_EventAvailable(ev)) {
            continue;
        }
        OLY_EventKey(ev, key, sizeof(key));
        if (OLYR_Board((olyPool_t)pool, key, &recs) > 0 && recs[0].steamId == id) {
            held++;
        }
    }
    OLYC_Reply(clientNum, va("^3Your stats%s:^7 medals ^3%d^7 gold, %d silver, %d bronze; %d personal bests, "
                             "%d attempts in them; %d server record%s on this map.",
                             pool == OLY_POOL_VERIFIED ? "" : pool == OLY_POOL_GUID ? " (no Steam id)" : " (unverified)",
                             st.gold, st.silver, st.bronze, st.marks, st.attempts, held, held == 1 ? "" : "s"));
}

/*
==============================================================================
The entry point (Cmd_Say_f)
==============================================================================
*/

qboolean OLY_ChatCommand(gentity_t *ent, const char *text) {
    const char *names[OLY_MAX_EVENTS];
    olyChatReq_t req;
    olyChatParse_t parsed;
    int clientNum, numNames;
    const olyEvent_t *ev;

    if (!OLY_Enabled() || !ent || !ent->client || !text) {
        return qfalse;
    }
    numNames = OLYC_EventNames(names);
    parsed = OLYC_Parse(text, names, numNames, &req);
    if (parsed == OLYC_PARSE_CHAT) {
        return qfalse;
    }
    clientNum = ent - g_entities;
    if (clientNum < 0 || clientNum >= level.maxclients) {
        return qtrue;
    }
    if (!OLYC_Allow(clientNum)) {
        olyChatClient_t *cc = &olyChatClients[clientNum];

        if (level.time >= cc->slowNotice) {
            cc->slowNotice = level.time + OLYC_REFILL;
            G_LogPrintf("OlyChat: %d %s refused, too fast\n", clientNum, OLYC_CmdName(req.cmd));
            OLYC_Reply(clientNum, va("Slow down: one command every %d s.", OLYC_REFILL / 1000));
        }
        return qtrue;
    }
    if (parsed == OLYC_PARSE_BAD) {
        G_LogPrintf("OlyChat: %d %s refused, bad arguments\n", clientNum, OLYC_CmdName(req.cmd));
        OLYC_Reply(clientNum, va("%s: not a valid argument. !h for help, !events for the event names.",
                                 OLYC_CmdName(req.cmd)));
        return qtrue;
    }
    ev = req.event >= 0 ? OLY_EventAt(req.event) : NULL;
    G_LogPrintf("OlyChat: %d %s%s%s\n", clientNum, OLYC_CmdName(req.cmd), ev ? va(" %s", ev->name) : "",
                req.next ? " next" : req.page > 1 ? va(" %d", req.page) : "");

    switch (req.cmd) {
    case OLYC_CMD_HELP: OLYC_Help(clientNum, req.page); break;
    case OLYC_CMD_EVENTS: OLYC_Events(clientNum, req.page); break;
    case OLYC_CMD_RULES: OLYC_Rules(clientNum, ev ? ev : oly.event); break;
    case OLYC_CMD_VOTE: OLYC_Vote(ent, &req); break;
    case OLYC_CMD_YES: OLYC_Ballot(ent, 1); break;
    case OLYC_CMD_NO: OLYC_Ballot(ent, -1); break;
    case OLYC_CMD_VETO: OLYC_Veto(ent); break;
    case OLYC_CMD_TOP: OLYC_Top(clientNum, ev ? ev : oly.event); break;
    case OLYC_CMD_PB: OLYC_PB(ent, &req); break;
    case OLYC_CMD_RECORDS: OLYC_Records(clientNum, req.page); break;
    case OLYC_CMD_MEDALS: OLYC_Medals(ent); break;
    case OLYC_CMD_STATS: OLYC_Stats(ent); break;
    default: break;
    }
    return qtrue;
}
