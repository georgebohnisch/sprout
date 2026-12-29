/* Synthetic two-fork inputs. Exercise the exact parser linked into the PPC app. */
#include "resource_map.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t fork_bytes[86] = {
    [3]=16, [7]=24, [11]=8, [15]=62,
    [19]=4, [20]='T', 'e', 's', 't',
    [49]=28, [51]=50, /* list starts and name table */
    [54]='S','I','Z','E', [61]=10,
    [62]=255, 255, 0, 0, 1, 0, 0, 0, /* -1, first name, compressed */
    [74]=4, 'T','e','s','t'
};
static bool read_range(void *context, uint32_t offset, void *dest, uint32_t size) {
    uint32_t n = *(uint32_t *)context;
    assert(offset <= n && size <= n - offset);
    memcpy(dest, fork_bytes + offset, size);
    return true;
}
int main(void) {
    ResourcePage page;
    ResourceFork fork = {NULL, read_range, sizeof fork_bytes};
    fork.context = &fork.length;
    for (unsigned i = 1; i < sizeof fork_bytes; ++i) {
        fork.length = i;
        assert(!resource_page(&fork, NULL, NULL, 0, 32, &page));
    }
    fork.length = 0;
    assert(resource_page(&fork, NULL, NULL, 0, 32, &page) && !page.count);
    fork.length = sizeof fork_bytes;
    int16_t id = -1;
    assert(resource_page(&fork, "SIZE", &id, 0, 1, &page) && page.count == 1);
    ResourceEntry e = page.rows[0];
    assert(page.total == 1 && e.offset == 20 && e.bytes == 4 && e.id == -1);
    assert(!memcmp(e.name, "\004Test", 5) && e.attributes == 1);
    assert(resource_page(&fork, NULL, NULL, 1, 32, &page) && !page.count && page.total == 1);
    assert(resource_page(&fork, "vers", NULL, 0, 32, &page) && !page.total);
    id = 0;
    assert(resource_page(&fork, "SIZE", &id, 0, 32, &page) && !page.total);
    static const int positions[] = {0,4,8,12,48,50,52,58,60,64,67,16,74};
    for (unsigned i = 0; i < sizeof positions / sizeof positions[0]; ++i) {
        uint8_t *byte = &fork_bytes[positions[i]], original = *byte;
        *byte = 0xfe;
        assert(!resource_page(&fork, NULL, NULL, 0, 32, &page));
        *byte = original;
    }
    puts("PASS resource map: 85 truncations, 13 invalid offsets/counts, signed ID, name, filtering, paging");
    static char text[KitBlock+1];
    strcpy(text, "ababa");
    assert(replace_once(text, 5, "aba", "X") && !strcmp(text,"ababa"));
    assert(replace_once(text, 5, "missing", "X"));
    assert(!replace_once(text, 5, "bab", "123456") && !strcmp(text, "a123456a"));
    assert(!replace_once(text, 8, "123456", "") && !strcmp(text, "aa"));
    assert(replace_once(text, 4, "aa", "zz"));
    memset(text, 'x', KitBlock);
    text[0] = 'a';
    assert(replace_once(text, KitBlock, "a", "ab") && text[0] == 'a');
    assert(!replace_once(text, KitBlock, "a", "b") && text[0] == 'b');
    puts("PASS edit_text: overlapping, missing, expansion, deletion, embedded NUL, overflow and exact limit");
    return 0;
}
