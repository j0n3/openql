#ifndef G_OLYMPICS_CHATPARSE_H
#define G_OLYMPICS_CHATPARSE_H

// O-50: the Olympics chat commands ("!h", "!vote longjump"...), the parser.
// Chat is hostile input: this file turns a chat line into a request made only
// of values from static tables (a command from olyChatCmds, an index into the
// event table, a small page number), or says the line is not a command. No
// text of the line ever leaves it: callers print and log only the canonical
// names (OLYC_CmdName, the event table's name). It calls nothing of the game,
// so tests/olympics_chat_regression.c links it alone and throws junk at it.

#include "../qcommon/q_shared.h"

#define OLYC_MAX_CMD   8   // letters in a command name ("records")
#define OLYC_MAX_ARG   24  // characters in an argument (event names are shorter)
#define OLYC_MAX_LINE  48  // characters in a whole command line ("!" included)
#define OLYC_MAX_PAGE  20  // pages: 1..20, digits only

typedef enum {
    OLYC_CMD_NONE,
    OLYC_CMD_HELP,     // !h, !help [page]
    OLYC_CMD_EVENTS,   // !events [page]
    OLYC_CMD_RULES,    // !rules [event]
    OLYC_CMD_VOTE,     // !vote [event|next]
    OLYC_CMD_YES,      // !yes
    OLYC_CMD_NO,       // !no
    OLYC_CMD_VETO,     // !veto (admins)
    OLYC_CMD_TOP,      // !top [event]
    OLYC_CMD_PB,       // !pb [event|page]
    OLYC_CMD_RECORDS,  // !records [page]
    OLYC_CMD_MEDALS,   // !medals
    OLYC_CMD_STATS,    // !stats
    OLYC_NUM_CMDS
} olyChatCmd_t;

typedef enum {
    OLYC_PARSE_CHAT,  // not a command: the line is ordinary chat (it starts with no "!<command>" of the table)
    OLYC_PARSE_OK,    // a command, with req filled
    OLYC_PARSE_BAD    // a command of the table with arguments that are not allowed: swallowed, req->cmd set
} olyChatParse_t;

typedef struct {
    olyChatCmd_t cmd;
    int event;      // index into the event names given to OLYC_Parse, -1: none
    qboolean next;  // !vote next
    int page;       // 1..OLYC_MAX_PAGE (1 when not given)
} olyChatReq_t;

// text: the chat line as the client sent it. eventNames: the event table
// (names of [a-z0-9], at most OLYC_MAX_ARG characters; others never match).
olyChatParse_t OLYC_Parse(const char *text, const char *const *eventNames, int numEvents, olyChatReq_t *req);
// "!vote": the command's canonical name, from the table ("" for none)
const char *OLYC_CmdName(olyChatCmd_t cmd);

#endif
