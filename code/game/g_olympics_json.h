#ifndef G_OLYMPICS_JSON_H
#define G_OLYMPICS_JSON_H

typedef enum { OJ_NULL, OJ_OBJECT, OJ_ARRAY, OJ_STRING, OJ_NUMBER, OJ_BOOL } ojType_t;

typedef struct {
    ojType_t type;
    const char *key;   // member name inside an object, else NULL
    const char *str;
    double num;
    int child;         // first child index, -1 if none
    int next;          // next sibling index, -1 if none
} ojNode_t;

#define OJ_MAX_NODES 16384  // the stadium's station file with the park's venues (O-28)

extern ojNode_t ojNodes[OJ_MAX_NODES];

// Parses text in place; returns the root node index or -1 on error.
int OJ_Parse(char *text);
int OJ_Get(int obj, const char *key);
int OJ_Int(int obj, const char *key, int def);
float OJ_Float(int obj, const char *key, float def);
const char *OJ_Str(int obj, const char *key, const char *def);

#endif
