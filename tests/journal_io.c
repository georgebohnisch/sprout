/* Host test backend for the same journal logic. Temporary files persist
   between repeated application opens within the test, and disappear on exit. */
#include "journal.h"
#include <stdio.h>
#include <assert.h>
#include <unistd.h>
#include <string.h>
static FILE *files[8];
int simulate_full, flush_count, flush_error;
int log_flush(void) {
    ++flush_count;
    return flush_error;
}
int log_open_file(LogFile *fd, uint32_t file, bool create, uint32_t *size) {
    assert(file < 8);
    if (!files[file]) {
        if (!create)
            return -43;
        files[file] = tmpfile();
        assert(files[file]);
        assert(fwrite("PML1TEST", 1, 8, files[file]) == 8);
    }
    *fd = file;
    fseek(files[file], 0, SEEK_END);
    *size = ftell(files[file]);
    return 0;
}
int log_read_at(LogFile fd, uint32_t at, void *data, uint32_t n) {
    return fseek(files[fd], at, SEEK_SET) || fread(data, 1, n, files[fd]) != n ? -39 : 0;
}
int log_write_at(LogFile fd, uint32_t at, const void *data, uint32_t n) {
    if (fseek(files[fd], at, SEEK_SET))
        return -39;
    if (simulate_full == 1 + (fd == 0)) {
        fwrite(data, 1, n / 2, files[fd]);
        return -34;
    }
    if (simulate_full == 3 && fd > 0)
        simulate_full = 1; /* allow diagnostic prefix, fail while writing body */
    return fwrite(data, 1, n, files[fd]) == n ? 0 : -34;
}
int log_trim(LogFile fd, uint32_t length) {
    return fflush(files[fd]) || ftruncate(fileno(files[fd]), length) ? -39 : 0;
}
int log_close_file(LogFile fd) {
    return fflush(files[fd]);
}

/* Verify all bytes on the simulated disk, including the absence of any HTTP
   metadata, bearer token, or trailing bytes after the first RPC. */
void assert_body_file(unsigned file, const void *body, unsigned length) {
    FILE *f = files[file];
    unsigned char bytes[512];
    assert(f && length <= sizeof bytes && !fseek(f, 0, SEEK_END));
    assert(ftell(f) == 8 + (long)length && !fseek(f, 8, SEEK_SET));
    assert(fread(bytes, 1, length, f) == length && !memcmp(bytes, body, length));
}

void assert_no_text(const char *needle) {
    unsigned char bytes[60000];
    for (unsigned i = 0; i < 8; i++) {
        FILE *f = files[i];
        if (!f)
            continue;
        assert(!fseek(f, 0, SEEK_END) && ftell(f) <= (long)sizeof bytes);
        rewind(f);
        size_t n = fread(bytes, 1, sizeof bytes, f);
        size_t k = strlen(needle);
        for (size_t j = 0; j + k <= n; j++)
            assert(memcmp(bytes + j, needle, k));
    }
}
