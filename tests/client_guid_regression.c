/*
 * cl_guid: the client sends a stable per-install guid, the MD5 of its qkey
 * file salted with fs_game, that the Olympics records accept (OLY_GuidId).
 * From the repository root, no build needed:
 *
 * cc tests/client_guid_regression.c code/qcommon/{md5,q_shared,q_math}.c -lm \
 *    -o build/client-guid-test && build/client-guid-test
 */
#include "../code/qcommon/q_shared.h"
#include "../code/qcommon/qcommon.h"
#include "../code/client/cl_guid.h"
// The game's own cl_guid check. Its header wants g_local.h, which clashes with
// qcommon.h; the only thing it takes from there besides q_shared.h is this.
#define OLY_NO_SCORE 0x7fffffff
#include "../code/game/g_olympics_marks.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void QDECL Com_Printf(const char* fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}
void QDECL Com_Error(int code, const char* fmt, ...) {
    va_list ap;

    (void)code;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    exit(1);
}

// md5.c's Com_MD5File reads through the file system; the guid never does.
long FS_SV_FOpenFileRead(const char* filename, fileHandle_t* fp) {
    (void)filename;
    *fp = 0;
    return -1;
}
void FS_FCloseFile(fileHandle_t f) {
    (void)f;
}
int FS_Read(void* buffer, int len, fileHandle_t f) {
    (void)buffer;
    (void)len;
    (void)f;
    return 0;
}

static int failures;

#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (!(cond)) {                                       \
            failures++;                                      \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                             \
            printf("\n");                                    \
        }                                                    \
    } while (0)

static void HexOnlyUpper(const char* s) {
    int i;

    for (i = 0; s[i]; i++) {
        CHECK((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'A' && s[i] <= 'F'), "'%c' in %s is not upper case hex", s[i], s);
    }
}

int main(void) {
    static byte key[QKEY_SIZE];
    char guid[CL_GUID_LEN + 1], salted[CL_GUID_LEN + 1], again[CL_GUID_LEN + 1];
    char md5[33];
    int i;

    // The MD5 itself, against RFC 1321's test vectors.
    Com_MD5Buffer(NULL, 0, "abc", 3, md5);
    CHECK(!strcmp(md5, "900150983CD24FB0D6963F7D28E17F72"), "MD5(abc) = %s", md5);
    Com_MD5Buffer("a", 1, "bc", 2, md5);
    CHECK(!strcmp(md5, "900150983CD24FB0D6963F7D28E17F72"), "MD5(a + bc) = %s", md5);
    Com_MD5Buffer(NULL, 0, "", 0, md5);
    CHECK(!strcmp(md5, "D41D8CD98F00B204E9800998ECF8427E"), "MD5() = %s", md5);

    for (i = 0; i < QKEY_SIZE; i++) {
        key[i] = (byte)(i * 7 + 3);
    }

    // A qkey gives a 32 hex digit guid the Olympics records accept. Expected
    // values from Python hashlib.md5 over the same bytes, with the salt in front.
    CHECK(CL_GuidFromQKey(key, QKEY_SIZE, "", guid), "a %d byte qkey gives no guid", QKEY_SIZE);
    CHECK(strlen(guid) == CL_GUID_LEN, "guid \"%s\" is not %d characters", guid, CL_GUID_LEN);
    HexOnlyUpper(guid);
    CHECK(OLY_GuidId(guid) != 0, "OLY_GuidId rejects the guid \"%s\"", guid);
    CHECK(!strcmp(guid, "23398BB02C75378FB86BF1B62D860DEE"), "unsalted guid %s", guid);

    // Stable: the same key and salt give the same guid. NULL salt is no salt.
    CHECK(CL_GuidFromQKey(key, QKEY_SIZE, NULL, again) && !strcmp(guid, again), "NULL salt %s != %s", again, guid);

    // fs_game salts it, like ioq3: another mod sees another guid.
    CHECK(CL_GuidFromQKey(key, QKEY_SIZE, "mymod", salted), "salted qkey gives no guid");
    CHECK(strcmp(salted, guid) != 0, "the salt does not change the guid %s", guid);
    CHECK(OLY_GuidId(salted) != 0, "OLY_GuidId rejects the salted guid \"%s\"", salted);
    CHECK(!strcmp(salted, "20E61A76240D1EAE062652E89A808CD9"), "salted guid %s", salted);

    // Privacy: the guid is a hash, not the key in hex.
    CHECK(Q_stricmpn(guid, "030A11181F262D343B424950575E656C", CL_GUID_LEN) != 0, "the guid is the raw key");

    // A qkey of the wrong size (truncated, or not there) gives no guid.
    strcpy(again, "junk");
    CHECK(!CL_GuidFromQKey(key, QKEY_SIZE - 1, "", again), "a short qkey gives a guid");
    CHECK(again[0] == '\0', "a short qkey leaves \"%s\"", again);
    CHECK(!CL_GuidFromQKey(NULL, 0, "", again) && again[0] == '\0', "no qkey gives a guid");

    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("client guid regression OK\n");
    return 0;
}
