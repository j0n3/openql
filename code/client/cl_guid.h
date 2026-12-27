#ifndef CL_GUID_H
#define CL_GUID_H

// cl_guid, as ioquake3 sends it: a stable per-install id that servers (and the
// Olympics records, see code/game/g_olympics_marks.h) key players by when they
// have no Steam id. It is the MD5 of the random qkey file in the home path,
// salted with fs_game, so the key itself never leaves the machine and a mod
// cannot recover another mod's guid. Pure, for tests/client_guid_regression.c.

#define QKEY_FILE "qkey"
#define QKEY_SIZE 2048
#define CL_GUID_LEN 32

// Writes the guid of a qkey to out (CL_GUID_LEN + 1 bytes): 32 upper case hex
// digits. A key of the wrong size gives an empty guid and qfalse.
static ID_INLINE qboolean CL_GuidFromQKey(const byte* key, int keyLen, const char* salt, char* out) {
    out[0] = '\0';
    if (!key || keyLen != QKEY_SIZE) {
        return qfalse;
    }
    Com_MD5Buffer(salt, salt ? (int)strlen(salt) : 0, key, keyLen, out);
    return qtrue;
}

#endif
