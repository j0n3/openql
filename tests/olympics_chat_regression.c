/*
 * O-50: the Olympics chat command parser (code/game/g_olympics_chatparse.c)
 * against hostile chat. Known good lines give exactly their request; lines
 * that are not "!<command>" stay chat; everything else that names a command
 * (format specifiers, colour codes, quotes, semicolons, newlines, UTF-8,
 * huge numbers, names, unknown events, long lines) is refused; and a fuzz
 * run checks that whatever comes out is only a table value. From the
 * repository root (check.sh runs it):
 *
 * b=build/release-darwin-arm64/baseq3   (or build/release-linux-x86_64/baseq3)
 * cc -DQAGAME tests/olympics_chat_regression.c "$b"/game/g_olympics_chatparse.o \
 *    "$b"/qcommon/q_{math,shared}.o -lm -o build/olympics-chat-test && build/olympics-chat-test
 */
#include "../code/game/g_olympics_chatparse.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void QDECL Com_Error(int level, const char *error, ...) {
    (void)level;
    fprintf(stderr, "Com_Error: %s\n", error);
    exit(2);
}

void QDECL Com_Printf(const char *msg, ...) {
    (void)msg;
}

static const char *const names[] = {
    "longjump", "sprint", "strafe", "rjhigh", "pentathlon", "tunnelbfg", "icefall",
    /* names the parser must never match: not [a-z0-9], or too long */
    "bad name", "UPPER", "x;y", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "", "per%cent",
};
#define NUM_NAMES ((int)(sizeof(names) / sizeof(names[0])))
#define NUM_GOOD 7

static int failures, checks;

#define CHECK(cond, ...)                                                                                     \
    do {                                                                                                     \
        checks++;                                                                                            \
        if (!(cond)) {                                                                                       \
            failures++;                                                                                      \
            printf("FAIL line %d: ", __LINE__);                                                              \
            printf(__VA_ARGS__);                                                                             \
            printf("\n");                                                                                    \
        }                                                                                                    \
    } while (0)

static void Show(const char *s, char *out, int size) {
    int n = 0;

    for (; *s && n < size - 5; s++) {
        unsigned char c = (unsigned char)*s;

        n += snprintf(out + n, size - n, (c < 32 || c > 126) ? "\\x%02x" : "%c", c);
    }
    out[n] = '\0';
}

static void Expect(const char *text, olyChatParse_t want, olyChatCmd_t cmd, int event, int next, int page) {
    olyChatReq_t req;
    olyChatParse_t got = OLYC_Parse(text, names, NUM_NAMES, &req);
    char shown[512];

    Show(text ? text : "(null)", shown, sizeof(shown));
    CHECK(got == want, "\"%s\": parse %d, want %d", shown, got, want);
    if (want == OLYC_PARSE_CHAT) {
        CHECK(req.cmd == OLYC_CMD_NONE && req.event == -1, "\"%s\": chat with a request", shown);
        return;
    }
    CHECK(req.cmd == cmd, "\"%s\": command %d, want %d", shown, req.cmd, cmd);
    if (want == OLYC_PARSE_OK) {
        CHECK(req.event == event, "\"%s\": event %d, want %d", shown, req.event, event);
        CHECK(req.next == next, "\"%s\": next %d, want %d", shown, req.next, next);
        CHECK(req.page == page, "\"%s\": page %d, want %d", shown, req.page, page);
    }
}

#define OK(t, c, e, n, p) Expect(t, OLYC_PARSE_OK, c, e, n, p)
#define BAD(t, c) Expect(t, OLYC_PARSE_BAD, c, -1, 0, 1)
#define CHAT(t) Expect(t, OLYC_PARSE_CHAT, OLYC_CMD_NONE, -1, 0, 1)

static void TestGood(void) {
    OK("!h", OLYC_CMD_HELP, -1, 0, 1);
    OK("!help", OLYC_CMD_HELP, -1, 0, 1);
    OK("!H", OLYC_CMD_HELP, -1, 0, 1);
    OK("!HeLp 2", OLYC_CMD_HELP, -1, 0, 2);
    OK("!h 20", OLYC_CMD_HELP, -1, 0, 20);
    OK("!events", OLYC_CMD_EVENTS, -1, 0, 1);
    OK("!events 3", OLYC_CMD_EVENTS, -1, 0, 3);
    OK("!rules", OLYC_CMD_RULES, -1, 0, 1);
    OK("!rules sprint", OLYC_CMD_RULES, 1, 0, 1);
    OK("!vote", OLYC_CMD_VOTE, -1, 0, 1);
    OK("!vote longjump", OLYC_CMD_VOTE, 0, 0, 1);
    OK("!VOTE LongJump", OLYC_CMD_VOTE, 0, 0, 1);
    OK("!vote   longjump   ", OLYC_CMD_VOTE, 0, 0, 1);
    OK("!vote tunnelbfg", OLYC_CMD_VOTE, 5, 0, 1);
    OK("!vote next", OLYC_CMD_VOTE, -1, 1, 1);
    OK("!vote NEXT", OLYC_CMD_VOTE, -1, 1, 1);
    OK("!yes", OLYC_CMD_YES, -1, 0, 1);
    OK("!no", OLYC_CMD_NO, -1, 0, 1);
    OK("!NO ", OLYC_CMD_NO, -1, 0, 1);
    OK("!veto", OLYC_CMD_VETO, -1, 0, 1);
    OK("!top", OLYC_CMD_TOP, -1, 0, 1);
    OK("!top icefall", OLYC_CMD_TOP, 6, 0, 1);
    OK("!pb", OLYC_CMD_PB, -1, 0, 1);
    OK("!pb 2", OLYC_CMD_PB, -1, 0, 2);
    OK("!pb rjhigh", OLYC_CMD_PB, 3, 0, 1);
    OK("!records", OLYC_CMD_RECORDS, -1, 0, 1);
    OK("!records 4", OLYC_CMD_RECORDS, -1, 0, 4);
    OK("!medals", OLYC_CMD_MEDALS, -1, 0, 1);
    OK("!stats", OLYC_CMD_STATS, -1, 0, 1);
}

static void TestChat(void) {
    CHAT(NULL);
    CHAT("");
    CHAT("hello");
    CHAT("gg !h");
    CHAT(" !h");                 /* a command starts the line */
    CHAT("!");
    CHAT("!!");
    CHAT("! h");
    CHAT("!foo");
    CHAT("!helpme");
    CHAT("!h2");
    CHAT("!h;");
    CHAT("!vote;quit");
    CHAT("!^1h");
    CHAT("!%s");
    CHAT("!%n%n%n");
    CHAT("!h\n");
    CHAT("!h\"");
    CHAT("!recordsxx");
    CHAT("!aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    CHAT("!v\xc3\xb6te longjump");
    CHAT("\xef\xbc\x81h");       /* a full width "!" */
    CHAT("!rcon");
    CHAT("!kick");
    CHAT("!map");
    CHAT("!callvote");
    CHAT("!oly_event");
}

static void TestBad(void) {
    char longLine[2048];
    char huge[64];

    BAD("!vote longjump;oly_event sprint", OLYC_CMD_VOTE);
    BAD("!vote longjump; quit", OLYC_CMD_VOTE);
    BAD("!vote %s%n", OLYC_CMD_VOTE);
    BAD("!vote %s", OLYC_CMD_VOTE);
    BAD("!top %n", OLYC_CMD_TOP);
    BAD("!vote ^1sprint", OLYC_CMD_VOTE);
    BAD("!vote sprint^7", OLYC_CMD_VOTE);
    BAD("!vote \"sprint\"", OLYC_CMD_VOTE);
    BAD("!vote 'sprint'", OLYC_CMD_VOTE);
    BAD("!vote sprint\n", OLYC_CMD_VOTE);
    BAD("!vote sprint\nsay hi", OLYC_CMD_VOTE);
    BAD("!vote sprint\r", OLYC_CMD_VOTE);
    BAD("!vote sprint\t", OLYC_CMD_VOTE);
    CHAT("!vote\tsprint");         /* the tab is in the command word: not a command */
    BAD("!vote sprint\x7f", OLYC_CMD_VOTE);
    BAD("!vote spr\xc3\xa9int", OLYC_CMD_VOTE);
    BAD("!vote \xff\xfe", OLYC_CMD_VOTE);
    BAD("!vote sprint\\", OLYC_CMD_VOTE);
    BAD("!vote sprintx", OLYC_CMD_VOTE);
    BAD("!vote sprin", OLYC_CMD_VOTE);
    BAD("!vote unknown", OLYC_CMD_VOTE);
    BAD("!vote Sarge", OLYC_CMD_VOTE);  /* a player's name is never an argument */
    BAD("!vote 1", OLYC_CMD_VOTE);
    BAD("!vote longjump sprint", OLYC_CMD_VOTE);
    BAD("!vote next please", OLYC_CMD_VOTE);
    BAD("!vote bad name", OLYC_CMD_VOTE);
    BAD("!vote upper", OLYC_CMD_VOTE);    /* "UPPER" in the table is not a valid name */
    BAD("!vote UPPER", OLYC_CMD_VOTE);
    BAD("!vote aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", OLYC_CMD_VOTE);
    BAD("!vote x", OLYC_CMD_VOTE);
    BAD("!top next", OLYC_CMD_TOP);
    BAD("!rules next", OLYC_CMD_RULES);
    BAD("!rules 2", OLYC_CMD_RULES);
    BAD("!h 0", OLYC_CMD_HELP);
    BAD("!h 00", OLYC_CMD_HELP);
    BAD("!h 01", OLYC_CMD_HELP);
    BAD("!h 21", OLYC_CMD_HELP);
    BAD("!h 99", OLYC_CMD_HELP);
    BAD("!h 100", OLYC_CMD_HELP);
    BAD("!h 99999999999999999999", OLYC_CMD_HELP);
    BAD("!h 4294967297", OLYC_CMD_HELP);
    BAD("!h -1", OLYC_CMD_HELP);
    BAD("!h +1", OLYC_CMD_HELP);
    BAD("!h 1 2", OLYC_CMD_HELP);
    BAD("!h 0x10", OLYC_CMD_HELP);
    BAD("!h longjump", OLYC_CMD_HELP);
    BAD("!events sprint", OLYC_CMD_EVENTS);
    BAD("!pb 0", OLYC_CMD_PB);
    BAD("!pb 2x", OLYC_CMD_PB);
    BAD("!pb sprint 2", OLYC_CMD_PB);
    BAD("!yes please", OLYC_CMD_YES);
    BAD("!no 1", OLYC_CMD_NO);
    BAD("!veto all", OLYC_CMD_VETO);
    BAD("!medals 2", OLYC_CMD_MEDALS);
    BAD("!stats Sarge", OLYC_CMD_STATS);
    BAD("!records 0", OLYC_CMD_RECORDS);
    BAD("!vote                                          longjump", OLYC_CMD_VOTE);  /* over OLYC_MAX_LINE */

    memset(longLine, 'a', sizeof(longLine) - 1);
    longLine[sizeof(longLine) - 1] = '\0';
    memcpy(longLine, "!vote ", 6);
    BAD(longLine, OLYC_CMD_VOTE);
    memcpy(longLine, "!h     ", 7);
    BAD(longLine, OLYC_CMD_HELP);
    snprintf(huge, sizeof(huge), "!records %d", 2147483647);
    BAD(huge, OLYC_CMD_RECORDS);
}

/* the empty table and a NULL table match no event */
static void TestNoTable(void) {
    olyChatReq_t req;

    CHECK(OLYC_Parse("!vote longjump", NULL, 0, &req) == OLYC_PARSE_BAD, "a NULL table matched");
    CHECK(OLYC_Parse("!vote longjump", names, 0, &req) == OLYC_PARSE_BAD, "an empty table matched");
    CHECK(OLYC_Parse("!vote next", NULL, 0, &req) == OLYC_PARSE_OK && req.next, "next needs no table");
    CHECK(OLYC_Parse("!h", NULL, 0, &req) == OLYC_PARSE_OK && req.cmd == OLYC_CMD_HELP, "!h needs no table");
}

static void TestNames(void) {
    int c;

    for (c = OLYC_CMD_HELP; c < OLYC_NUM_CMDS; c++) {
        const char *n = OLYC_CmdName((olyChatCmd_t)c);
        olyChatReq_t req;
        int i;

        CHECK(n[0] == '!' && strlen(n) > 1 && strlen(n) <= OLYC_MAX_CMD + 1, "command %d's name \"%s\"", c, n);
        for (i = 1; n[i]; i++) {
            CHECK(n[i] >= 'a' && n[i] <= 'z', "command %d's name \"%s\" is not lowercase letters", c, n);
        }
        CHECK(OLYC_Parse(n, names, NUM_NAMES, &req) == OLYC_PARSE_OK && req.cmd == (olyChatCmd_t)c,
              "command %d's own name \"%s\" does not parse to it", c, n);
    }
    CHECK(!strcmp(OLYC_CmdName(OLYC_CMD_NONE), ""), "OLYC_CMD_NONE has a name");
    CHECK(!strcmp(OLYC_CmdName(OLYC_NUM_CMDS), ""), "OLYC_NUM_CMDS has a name");
    CHECK(!strcmp(OLYC_CmdName((olyChatCmd_t)-5), ""), "a negative command has a name");
    CHECK(!strcmp(OLYC_CmdName((olyChatCmd_t)1000), ""), "command 1000 has a name");
}

/* Whatever the line, the request holds only table values, and an OK line is
   made of letters, digits and spaces after its "!". */
static void CheckInvariants(const char *text, olyChatParse_t got, const olyChatReq_t *req) {
    char shown[512];
    int i, len = (int)strlen(text);

    Show(text, shown, sizeof(shown));
    CHECK(got == OLYC_PARSE_CHAT || got == OLYC_PARSE_OK || got == OLYC_PARSE_BAD, "\"%s\": result %d", shown, got);
    CHECK(req->page >= 1 && req->page <= OLYC_MAX_PAGE, "\"%s\": page %d", shown, req->page);
    if (got == OLYC_PARSE_CHAT) {
        CHECK(req->cmd == OLYC_CMD_NONE && req->event == -1 && !req->next, "\"%s\": chat with a request", shown);
        return;
    }
    CHECK(req->cmd > OLYC_CMD_NONE && req->cmd < OLYC_NUM_CMDS, "\"%s\": command %d", shown, req->cmd);
    CHECK(text[0] == '!', "\"%s\": a command without \"!\"", shown);
    if (got != OLYC_PARSE_OK) {
        return;
    }
    CHECK(len <= OLYC_MAX_LINE, "\"%s\": OK at %d characters", shown, len);
    for (i = 1; i < len; i++) {
        unsigned char c = (unsigned char)text[i];

        CHECK((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ',
              "\"%s\": OK with character %d", shown, c);
    }
    CHECK(req->event >= -1 && req->event < NUM_GOOD, "\"%s\": event %d (only the valid names)", shown, req->event);
    if (req->event >= 0) {
        /* the line ends with that exact name, whatever the case */
        const char *name = names[req->event];
        int nl = (int)strlen(name), end = len;

        while (end > 0 && text[end - 1] == ' ') {
            end--;
        }
        CHECK(end >= nl && !strncasecmp(text + end - nl, name, nl) && text[end - nl - 1] == ' ',
              "\"%s\": event %s is not its argument", shown, name);
        CHECK(req->cmd == OLYC_CMD_VOTE || req->cmd == OLYC_CMD_TOP || req->cmd == OLYC_CMD_PB ||
              req->cmd == OLYC_CMD_RULES, "\"%s\": an event for command %d", shown, req->cmd);
    }
    if (req->next) {
        CHECK(req->cmd == OLYC_CMD_VOTE && req->event == -1, "\"%s\": next for command %d", shown, req->cmd);
    }
}

static unsigned rng = 0x12345678u;

static unsigned Rand(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void TestFuzz(void) {
    static const char *const prefixes[] = {
        "!", "!h", "!h ", "!vote ", "!VOTE ", "!vote next", "!top ", "!pb ", "!records ", "!yes", "!rules ",
        "!vote longjump", "!events ", "", "!vo", "!medals", "!stats ",
    };
    static const char *const pieces[] = {
        "%s", "%n", "%d", "%x", "%%", "^1", "^7", "^", "\"", "'", ";", "\\", "\n", "\r", "\t", " ", "  ",
        "longjump", "LONGJUMP", "sprint", "next", "Sarge", "1", "2", "20", "21", "0", "99999999999999999999",
        "-1", "\xc3\xa9", "\xff", "\x80", "\x01", "\x1b[31m", "quit", "rcon", "oly_event", "kick", "$", "{", "}",
        "tunnelbfg", "pentathlon", "x;y", "bad name", "UPPER",
    };
    char line[256];
    olyChatReq_t req;
    int iter, ok = 0, bad = 0, chat = 0;

    for (iter = 0; iter < 300000; iter++) {
        int n = 0, parts = (int)(Rand() % 6), k;
        olyChatParse_t got;

        n = snprintf(line, sizeof(line), "%s", prefixes[Rand() % (sizeof(prefixes) / sizeof(prefixes[0]))]);
        for (k = 0; k < parts && n < (int)sizeof(line) - 40; k++) {
            if (Rand() % 4 == 0) {
                /* a random byte (not NUL) */
                line[n++] = (char)(1 + Rand() % 255);
                line[n] = '\0';
            } else {
                n += snprintf(line + n, sizeof(line) - n, "%s",
                              pieces[Rand() % (sizeof(pieces) / sizeof(pieces[0]))]);
            }
        }
        got = OLYC_Parse(line, names, NUM_NAMES, &req);
        CheckInvariants(line, got, &req);
        ok += got == OLYC_PARSE_OK;
        bad += got == OLYC_PARSE_BAD;
        chat += got == OLYC_PARSE_CHAT;
    }
    printf("fuzz: 300000 lines, %d commands, %d refused, %d chat\n", ok, bad, chat);
    CHECK(ok > 1000 && bad > 1000 && chat > 1000, "the fuzz did not reach every outcome");
}

int main(void) {
    TestGood();
    TestChat();
    TestBad();
    TestNoTable();
    TestNames();
    TestFuzz();
    printf("%d checks, %d failures\n", checks, failures);
    if (failures) {
        printf("OLYMPICS CHAT REGRESSION FAIL\n");
        return 1;
    }
    printf("OLYMPICS CHAT REGRESSION OK\n");
    return 0;
}
