// Minimal JSON reader for Olympics files: objects, arrays, strings, numbers.
// Strings are decoded in place, so the text buffer must stay alive and
// writable while the nodes are used. One document at a time.

#include "g_local.h"
#include "g_olympics_json.h"

ojNode_t ojNodes[OJ_MAX_NODES];
static int ojCount;
static char *ojP;
static qboolean ojErr;

static void OJ_Skip(void) {
    while (*ojP == ' ' || *ojP == '\t' || *ojP == '\n' || *ojP == '\r') {
        ojP++;
    }
}

// ojP sits on the opening quote; decodes the string in place
static char *OJ_String(void) {
    char *start, *out;

    ojP++;
    start = out = ojP;
    while (*ojP && *ojP != '"') {
        if (*ojP == '\\') {
            ojP++;
            switch (*ojP) {
            case 'n': *out++ = '\n'; break;
            case 't': *out++ = '\t'; break;
            case 'r': *out++ = '\r'; break;
            case 'b': *out++ = '\b'; break;
            case 'f': *out++ = '\f'; break;
            case 'u': {
                int k;
                for (k = 0; k < 4 && ojP[1]; k++) {
                    ojP++;
                }
                *out++ = '?';
                break;
            }
            case '\0':
                ojErr = qtrue;
                return start;
            default:
                *out++ = *ojP;
                break;
            }
            ojP++;
        } else {
            *out++ = *ojP++;
        }
    }
    if (*ojP != '"') {
        ojErr = qtrue;
        return start;
    }
    ojP++;
    *out = '\0';
    return start;
}

static int OJ_Value(const char *key) {
    int idx;

    OJ_Skip();
    if (ojErr || ojCount >= OJ_MAX_NODES) {
        ojErr = qtrue;
        return -1;
    }
    idx = ojCount++;
    Com_Memset(&ojNodes[idx], 0, sizeof(ojNodes[idx]));
    ojNodes[idx].key = key;
    ojNodes[idx].child = -1;
    ojNodes[idx].next = -1;

    if (*ojP == '{' || *ojP == '[') {
        qboolean isObject = (*ojP == '{');
        char close = isObject ? '}' : ']';
        int last = -1;

        ojNodes[idx].type = isObject ? OJ_OBJECT : OJ_ARRAY;
        ojP++;
        OJ_Skip();
        if (*ojP == close) {
            ojP++;
            return idx;
        }
        while (!ojErr) {
            const char *childKey = NULL;
            int c;

            OJ_Skip();
            if (isObject) {
                if (*ojP != '"') {
                    ojErr = qtrue;
                    break;
                }
                childKey = OJ_String();
                OJ_Skip();
                if (*ojP != ':') {
                    ojErr = qtrue;
                    break;
                }
                ojP++;
            }
            c = OJ_Value(childKey);
            if (c < 0) {
                break;
            }
            if (last < 0) {
                ojNodes[idx].child = c;
            } else {
                ojNodes[last].next = c;
            }
            last = c;
            OJ_Skip();
            if (*ojP == ',') {
                ojP++;
                continue;
            }
            if (*ojP == close) {
                ojP++;
                break;
            }
            ojErr = qtrue;
        }
    } else if (*ojP == '"') {
        ojNodes[idx].type = OJ_STRING;
        ojNodes[idx].str = OJ_String();
    } else if (!Q_strncmp(ojP, "true", 4) || !Q_strncmp(ojP, "false", 5)) {
        ojNodes[idx].type = OJ_BOOL;
        ojNodes[idx].num = (*ojP == 't') ? 1 : 0;
        ojP += (*ojP == 't') ? 4 : 5;
    } else if (!Q_strncmp(ojP, "null", 4)) {
        ojNodes[idx].type = OJ_NULL;
        ojP += 4;
    } else {
        char num[64];
        int n = 0;

        while ((*ojP >= '0' && *ojP <= '9') || *ojP == '-' || *ojP == '+' || *ojP == '.' ||
               *ojP == 'e' || *ojP == 'E') {
            if (n < (int)sizeof(num) - 1) {
                num[n++] = *ojP;
            }
            ojP++;
        }
        num[n] = '\0';
        if (!n) {
            ojErr = qtrue;
            return -1;
        }
        ojNodes[idx].type = OJ_NUMBER;
        ojNodes[idx].num = atof(num);
    }
    return ojErr ? -1 : idx;
}

int OJ_Parse(char *text) {
    ojCount = 0;
    ojErr = qfalse;
    ojP = text;
    return OJ_Value(NULL);
}

int OJ_Get(int obj, const char *key) {
    int c;

    if (obj < 0 || ojNodes[obj].type != OJ_OBJECT) {
        return -1;
    }
    for (c = ojNodes[obj].child; c >= 0; c = ojNodes[c].next) {
        if (ojNodes[c].key && !strcmp(ojNodes[c].key, key)) {
            return c;
        }
    }
    return -1;
}

int OJ_Int(int obj, const char *key, int def) {
    int n = OJ_Get(obj, key);

    return (n >= 0 && ojNodes[n].type == OJ_NUMBER) ? (int)ojNodes[n].num : def;
}

const char *OJ_Str(int obj, const char *key, const char *def) {
    int n = OJ_Get(obj, key);

    return (n >= 0 && ojNodes[n].type == OJ_STRING) ? ojNodes[n].str : def;
}


float OJ_Float(int obj, const char *key, float def) {
    int n = OJ_Get(obj, key);

    return (n >= 0 && ojNodes[n].type == OJ_NUMBER) ? (float)ojNodes[n].num : def;
}
