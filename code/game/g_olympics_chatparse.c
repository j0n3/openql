// O-50: the Olympics chat commands, the parser (see g_olympics_chatparse.h).
//
// The rules, strict on purpose:
// - a command is "!" then 1..OLYC_MAX_CMD ASCII letters, matched exactly
//   (lowercased) against olyChatCmds; anything else is ordinary chat;
// - once the command matched, the rest of the line may only hold ASCII
//   letters, digits and spaces, and the whole line at most OLYC_MAX_LINE
//   characters: a colour code, a quote, a semicolon, a "%", a control
//   character, a byte over 127 or a longer line makes it OLYC_PARSE_BAD;
// - at most one argument, of the kind the command takes: an event name that
//   is exactly one in the table (lowercased), "next" for !vote, or a page
//   number of digits only, 1..OLYC_MAX_PAGE, no leading zero.
// Player names are never an argument.

#include "g_olympics_chatparse.h"

typedef enum {
    OLYC_ARG_NONE,         // no argument
    OLYC_ARG_PAGE,         // optional page
    OLYC_ARG_EVENT,        // optional event
    OLYC_ARG_VOTE,         // optional event or "next"
    OLYC_ARG_EVENT_PAGE    // optional event or page
} olyChatArg_t;

static const struct {
    const char *name;  // without the "!"
    olyChatCmd_t cmd;
    olyChatArg_t arg;
} olyChatCmds[] = {
    {"h", OLYC_CMD_HELP, OLYC_ARG_PAGE},
    {"help", OLYC_CMD_HELP, OLYC_ARG_PAGE},
    {"events", OLYC_CMD_EVENTS, OLYC_ARG_PAGE},
    {"rules", OLYC_CMD_RULES, OLYC_ARG_EVENT},
    {"vote", OLYC_CMD_VOTE, OLYC_ARG_VOTE},
    {"yes", OLYC_CMD_YES, OLYC_ARG_NONE},
    {"no", OLYC_CMD_NO, OLYC_ARG_NONE},
    {"veto", OLYC_CMD_VETO, OLYC_ARG_NONE},
    {"top", OLYC_CMD_TOP, OLYC_ARG_EVENT},
    {"pb", OLYC_CMD_PB, OLYC_ARG_EVENT_PAGE},
    {"records", OLYC_CMD_RECORDS, OLYC_ARG_PAGE},
    {"medals", OLYC_CMD_MEDALS, OLYC_ARG_NONE},
    {"stats", OLYC_CMD_STATS, OLYC_ARG_NONE},
};

#define OLYC_NUM_TABLE ((int)(sizeof(olyChatCmds) / sizeof(olyChatCmds[0])))

static const char *const olyChatCanon[OLYC_NUM_CMDS] = {
    "", "!h", "!events", "!rules", "!vote", "!yes", "!no", "!veto", "!top", "!pb", "!records", "!medals", "!stats",
};

const char *OLYC_CmdName(olyChatCmd_t cmd) {
    if ((int)cmd <= OLYC_CMD_NONE || (int)cmd >= OLYC_NUM_CMDS) {
        return "";
    }
    return olyChatCanon[cmd];
}

static int OLYC_IsLetter(int c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int OLYC_IsDigit(int c) {
    return c >= '0' && c <= '9';
}

static int OLYC_Lower(int c) {
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

// A page: digits only, no leading zero, 1..OLYC_MAX_PAGE. -1 when not one.
static int OLYC_Page(const char *tok, int len) {
    int i, v = 0;

    if (len < 1 || len > 2 || tok[0] == '0') {
        return -1;
    }
    for (i = 0; i < len; i++) {
        if (!OLYC_IsDigit((unsigned char)tok[i])) {
            return -1;
        }
        v = v * 10 + (tok[i] - '0');
    }
    return v >= 1 && v <= OLYC_MAX_PAGE ? v : -1;
}

// A name of the event table: [a-z0-9], 1..OLYC_MAX_ARG characters.
static int OLYC_ValidName(const char *name) {
    int i;

    if (!name) {
        return 0;
    }
    for (i = 0; name[i]; i++) {
        if (i >= OLYC_MAX_ARG || !((name[i] >= 'a' && name[i] <= 'z') || OLYC_IsDigit((unsigned char)name[i]))) {
            return 0;
        }
    }
    return i > 0;
}

// The index of the event whose name is exactly tok (already lowercased), or -1.
static int OLYC_Event(const char *tok, const char *const *names, int num) {
    int i;

    if (!names || num <= 0) {
        return -1;
    }
    for (i = 0; i < num; i++) {
        if (OLYC_ValidName(names[i]) && !strcmp(names[i], tok)) {
            return i;
        }
    }
    return -1;
}

olyChatParse_t OLYC_Parse(const char *text, const char *const *eventNames, int numEvents, olyChatReq_t *req) {
    char cmd[OLYC_MAX_CMD + 1];
    char arg[OLYC_MAX_ARG + 1];
    const char *p;
    int i, n, len, numArgs = 0, argLen = 0;
    olyChatArg_t kind = OLYC_ARG_NONE;

    req->cmd = OLYC_CMD_NONE;
    req->event = -1;
    req->next = qfalse;
    req->page = 1;
    if (!text || text[0] != '!') {
        return OLYC_PARSE_CHAT;
    }

    // the command: letters up to a space or the end, matched exactly
    p = text + 1;
    for (n = 0; p[n] && p[n] != ' '; n++) {
        if (n >= OLYC_MAX_CMD || !OLYC_IsLetter((unsigned char)p[n])) {
            return OLYC_PARSE_CHAT;
        }
        cmd[n] = (char)OLYC_Lower((unsigned char)p[n]);
    }
    if (!n) {
        return OLYC_PARSE_CHAT;
    }
    cmd[n] = '\0';
    for (i = 0; i < OLYC_NUM_TABLE; i++) {
        if (!strcmp(olyChatCmds[i].name, cmd)) {
            req->cmd = olyChatCmds[i].cmd;
            kind = olyChatCmds[i].arg;
            break;
        }
    }
    if (req->cmd == OLYC_CMD_NONE) {
        return OLYC_PARSE_CHAT;
    }

    // from here the line is the command's: whatever is wrong in it is BAD
    for (len = 0; text[len]; len++) {
        if (len >= OLYC_MAX_LINE) {
            return OLYC_PARSE_BAD;
        }
    }
    for (p += n; *p; p++) {
        int c = (unsigned char)*p;

        if (c == ' ') {
            if (argLen) {
                argLen = 0;  // the end of an argument
            }
            continue;
        }
        if (!OLYC_IsLetter(c) && !OLYC_IsDigit(c)) {
            return OLYC_PARSE_BAD;
        }
        if (!argLen) {
            if (++numArgs > 1) {
                return OLYC_PARSE_BAD;
            }
        }
        if (argLen >= OLYC_MAX_ARG) {
            return OLYC_PARSE_BAD;
        }
        arg[argLen++] = (char)OLYC_Lower(c);
        arg[argLen] = '\0';
    }
    if (!numArgs) {
        return OLYC_PARSE_OK;  // every command's argument is optional
    }
    argLen = (int)strlen(arg);

    switch (kind) {
    case OLYC_ARG_PAGE:
        req->page = OLYC_Page(arg, argLen);
        if (req->page < 0) {
            req->page = 1;
            return OLYC_PARSE_BAD;
        }
        return OLYC_PARSE_OK;
    case OLYC_ARG_EVENT:
        req->event = OLYC_Event(arg, eventNames, numEvents);
        return req->event >= 0 ? OLYC_PARSE_OK : OLYC_PARSE_BAD;
    case OLYC_ARG_VOTE:
        if (!strcmp(arg, "next")) {
            req->next = qtrue;
            return OLYC_PARSE_OK;
        }
        req->event = OLYC_Event(arg, eventNames, numEvents);
        return req->event >= 0 ? OLYC_PARSE_OK : OLYC_PARSE_BAD;
    case OLYC_ARG_EVENT_PAGE:
        if (OLYC_IsDigit((unsigned char)arg[0])) {
            req->page = OLYC_Page(arg, argLen);
            if (req->page < 0) {
                req->page = 1;
                return OLYC_PARSE_BAD;
            }
            return OLYC_PARSE_OK;
        }
        req->event = OLYC_Event(arg, eventNames, numEvents);
        return req->event >= 0 ? OLYC_PARSE_OK : OLYC_PARSE_BAD;
    default:
        return OLYC_PARSE_BAD;  // an argument to a command that takes none
    }
}
