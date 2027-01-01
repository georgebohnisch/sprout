#ifndef SPROUT_PROFILE_H
#define SPROUT_PROFILE_H
#include "classic.h"

typedef struct {
    uint32_t version;
    uint16_t rootLen, certLen, keyLen;
    uint8_t transport, auth;
    char token[TokenChars];
    uint8_t next[SeedBytes], root[768], cert[768], secret[256];
    char hostname[HostChars + 1];
    uint8_t checksum[32];
} Profile;

/* The old record ended with its checksum where hostname now starts. */
enum { LegacyBytes = offsetof(Profile, hostname) + 32 };
_Static_assert(LegacyBytes == 2124 && sizeof(Profile) == LegacyBytes + 32, "profile layout");
size_t encode_profile(Profile *disk, const Profile *settings);
bool check_profile(Profile *value, size_t bytes);
#endif
