#ifndef SPROUT_RELEASE_H
#define SPROUT_RELEASE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RELEASE_HOST "api.github.com"
#define ASSET_HOST "release-assets.githubusercontent.com"
#define RELEASE_BASE "/repos/georgebohnisch/sprout/releases/"
#define RELEASE_PATH RELEASE_BASE "latest"
#define RELEASE_LINK "https://github.com/georgebohnisch/sprout/releases/latest"
enum { VersionSize = 16, ReleaseLimit = 16384, AssetPathSize = 3072 };
typedef struct {
    char version[VersionSize];
    uint64_t id;
    uint32_t size;
    uint8_t sha256[32];
} Release;
int compare_release(const char *a, const char *b);
bool read_release(char *json, size_t length, Release *release);
bool asset_redirect(const char *headers, size_t length, char path[AssetPathSize]);
bool release_due(uint32_t ticks, uint32_t last, bool checked);
#endif
