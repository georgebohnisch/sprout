#ifndef SPROUT_DOWNLOAD_H
#define SPROUT_DOWNLOAD_H
#include "release.h"
#include <Multiverse.h>
#include <psa/crypto.h>

/* This lives in the same allocation as the release JSON, never both. */
typedef struct {
    FSSpec destination, stage;
    int16_t fd;
    bool staged;
    psa_hash_operation_t hash;
    size_t buffered;
    uint8_t block[8192];
} Download;

enum { BadPackage = -209, BadDigest = -210, SavedNotFlushed = -211 };
int choose_download(const Release *asset, FSSpec *dest);
int begin_download(Download *file, const FSSpec *dest);
int write_download(Download *file, const uint8_t *p, size_t n);
int finish_download(Download *file, const Release *asset);
void discard_download(Download *file);
#endif
