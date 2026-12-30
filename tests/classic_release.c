#include "release.h"
#include "../native/kit/kit.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <yyjson.h>

#define HASH "sha256:88621248d00bdcf3d2b8ff678f78712a38ac8d64351159735eb6ffcd0e01806e"
#define ASSET "\"id\":967860190,\"digest\":\"" HASH "\","

static bool accepts(const char *tag, const char *draft, const char *pre, const char *name,
                    const char *state, int size) {
    char text[512];
    Release result;
    int n = snprintf(text, sizeof text,
        "{\"tag_name\":\"%s\",\"draft\":%s,\"prerelease\":%s,\"assets\":["
        "{\"name\":\"other\"},{" ASSET "\"name\":\"%s\",\"state\":\"%s\",\"size\":%d}]}",
        tag, draft, pre, name, state, size);
    if (!read_release(text, n, &result))
        return false;
    assert(!strcmp(result.version, "0.5.10"));
    assert(result.id == 967860190 && result.size == (uint32_t)size);
    assert(result.sha256[0] == 0x88 && result.sha256[31] == 0x6e);
    return true;
}

int main(void) {
    char id[21];
    assert(!strcmp(decimal64(id, 967860190), "967860190"));
    assert(!strcmp(decimal64(id, UINT64_MAX), "18446744073709551615"));
    assert(compare_release("0.5.10", "0.5.9") > 0);
    assert(compare_release("1.0.0", "0.99.99") > 0);
    assert(compare_release("0.5.3", "0.5.4") < 0);
    assert(compare_release("0.5.4", "0.5.4") == 0);
    assert(compare_release("0.5.4-rc1", "0.5.3") == 0);
    const char *name = "Sprout-0.5.10.bin";
    assert(accepts("v0.5.10","false","false",name,"uploaded",735360));
    assert(!accepts("v0.5.10","true","false",name,"uploaded",735360));
    assert(!accepts("v0.5.10","false","true",name,"uploaded",735360));
    assert(!accepts("v0.5.10","false","null",name,"uploaded",735360));
    assert(!accepts("v0.5.10","false","false",name,"starter",735360));
    assert(!accepts("v0.5.10","false","false",name,"uploaded",0));
    assert(!accepts("v0.5.10","false","false","Sprout-0.5.3.bin","uploaded",735360));
    assert(!accepts("v0.5.10\\u0000bad","false","false",name,"uploaded",735360));
    assert(!accepts("v0.5.10-beta","false","false",name,"uploaded",735360));
    assert(!accepts("v0.5.010","false","false",name,"uploaded",735360));
    assert(!accepts("v0.5","false","false",name,"uploaded",735360));
    assert(!accepts("v0.5.10000","false","false",name,"uploaded",735360));
    char buf[64] = "{";
    Release out;
    assert(!read_release(buf, 1, &out) && !read_release(buf, ReleaseLimit + 1, &out));
    static char limit[ReleaseLimit + YYJSON_PADDING_SIZE] =
        "{\"tag_name\":\"v12.0.1\",\"draft\":false,\"prerelease\":false,"
        "\"assets\":[{" ASSET "\"name\":\"Sprout-12.0.1.bin\",\"state\":\"uploaded\",\"size\":768}]}";
    size_t used = strlen(limit);
    memset(limit + used, ' ', ReleaseLimit - used);
    assert(read_release(limit, ReleaseLimit, &out) && !strcmp(out.version, "12.0.1"));
    char test[512] = "{\"tag_name\":\"v1.0.1\",\"draft\":false,\"prerelease\":false,"
        "\"assets\":[{" ASSET "\"name\":\"Sprout-1.0.1.bin\",\"state\":\"uploaded\",\"size\":768}]}";
    strstr(test, HASH)[13] = 'X';
    assert(!read_release(test, strlen(test), &out) && !strcmp(out.version, "12.0.1"));
    assert(!accepts("v0.5.10","false","false",name,"uploaded",127));
    assert(!accepts("v0.5.10","false","false",name,"uploaded",134217729));
    const uint32_t day = 86400u * 60, start = UINT32_MAX - 60;
    assert(release_due(0, 0, false));
    assert(release_due(10, 1, false));
    assert(!release_due(start + day - 1, start, true));
    assert(release_due(start + day, start, true));
    assert(!release_due(200, 100, true));
    puts("PASS release ID, version, bounded asset, SHA-256 format, launch and daily schedule across tick wrap");
    char path[AssetPathSize], headers[4096];
#define DEST ASSET_HOST "/github-production-release-asset/12/abc"
    int n = snprintf(headers, sizeof headers, "HTTP/1.1 302 Found\r\nLoCaTion: https://" DEST "?s=%0900d\r\n\r\n", 1);
    assert(asset_redirect(headers,n,path) && strlen(path)>900 && path[0]=='/');
    for (int i=0;i<n;i++)
        assert(!asset_redirect(headers,i,path));
    const char *bad[] = {"http://" DEST, "https://" ASSET_HOST ".example.org/file",
                         "https://" ASSET_HOST "@example.org/file", "https://" ASSET_HOST "/other",
                         "https://" DEST " HTTP/1.1", "https://" DEST "#fragment", "https://" DEST "\\bad",
                         "https://" DEST "\r\nLocation: https://" DEST};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        n = snprintf(headers, sizeof headers, "HTTP/1.1 302 Found\r\nLocation: %s\r\n\r\n", bad[i]);
        assert(!asset_redirect(headers,n,path));
    }
    n = snprintf(headers, sizeof headers, "HTTP/1.1 302 Found\r\nLocation: https://" DEST "?s=%03200d\r\n\r\n", 1);
    assert(!asset_redirect(headers,n,path));
    puts("PASS single HTTPS release asset destination, long signed query, truncation and foreign redirect rejection");
}
