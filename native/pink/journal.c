/* Synchronous append-only data, then index. Only the last index record is
   needed at startup. File positions in the classic File Manager are signed
   32-bit, so roll over to a new data file before a whole body won't fit. */
#include "journal.h"
#include "../kit/kit.h"
#include <string.h>
#include <monocypher.h>

enum { HeaderBytes = 8, InvalidLog = -39, Full = -34 };
#ifndef LOG_FILE_MAX
#define LOG_FILE_MAX INT32_MAX
#endif
static LogFile directory = -1, data = -1;
static uint32_t segment, end, rows;
static int fault;
static uint32_t index_at(uint32_t i) {
    return HeaderBytes + i * sizeof(LogRow);
}
static int finish(LogFile *f) {
    if (*f == -1)
        return 0;
    int err = log_close_file(*f);
    *f = -1;
    return err;
}
static uint32_t checksum(const LogRow *row) {
    uint32_t sig;
    crypto_blake2b((uint8_t *)&sig, sizeof sig, (const uint8_t *)row, offsetof(LogRow, check));
    return sig;
}
int journal_rows(unsigned first, unsigned n, LogRow *out) {
    if (directory == -1 || first > rows || n > rows - first)
        return InvalidLog;
    int err = log_read_at(directory, index_at(first), out, n * sizeof *out);
    if (err)
        return err;
    for (unsigned i = 0; i < n; i++) {
        const LogRow *r = out + i;
        if (!r->file || r->file > first + i + 1 || r->stored > KitLimit ||
            (r->stored && r->stored != r->bytes) || r->end < (uint32_t)HeaderBytes + r->stored ||
            r->end > LOG_FILE_MAX || r->kind >= LogToolBase + ToolCount || r->result > LogFailed ||
            r->check != checksum(r))
            return InvalidLog;
    }
    return 0;
}
int journal_close(void) {
    int err = finish(&data), indexError = finish(&directory);
    return err ? err : indexError;
}
int journal_open(unsigned *count) {
    *count = rows = 0;
    segment = 1;
    end = HeaderBytes;
    uint32_t size;
    fault = log_open_file(&directory, 0, true, &size);
    if (fault)
        return fault;
    if (size < HeaderBytes || (size - HeaderBytes) % sizeof(LogRow))
        return fault = InvalidLog;
    rows = (size - HeaderBytes) / sizeof(LogRow);
    if (rows) {
        LogRow last;
        fault = journal_rows(rows - 1, 1, &last);
        if (fault)
            return fault;
        segment = last.file;
        end = last.end;
    }
    *count = rows;
    fault = log_open_file(&data, segment, !rows, &size);
    if (!fault && size < end)
        fault = InvalidLog;
    if (!fault && size > end)
        fault = log_trim(data, end); /* incomplete append */
    return fault;
}
int journal_read(const LogRow *row, unsigned offset, void *dest, unsigned length) {
    if (!row || !row->stored || offset > row->stored || length > row->stored - offset ||
        row->check != checksum(row))
        return InvalidLog;
    LogFile fd = data;
    uint32_t at = row->end - row->stored + offset;
    if (row->file == segment && fd != -1)
        return log_read_at(fd, at, dest, length);
    uint32_t size;
    int err = log_open_file(&fd, row->file, false, &size);
    if (err)
        return err;
    err = log_read_at(fd, at, dest, length);
    int closeErr = log_close_file(fd);
    return err ? err : closeErr;
}
int journal_add(LogRow *row, const void *raw, unsigned n) {
    if (fault)
        return fault;
    if (n > KitLimit || (n && (!raw || n != row->bytes)))
        return InvalidLog;
    if (index_at(rows) > INT32_MAX - sizeof(LogRow))
        return Full;
    if (n > LOG_FILE_MAX - end) {
        uint32_t size;
        LogFile next;
        int err = log_open_file(&next, segment + 1, true, &size);
        if (err)
            return err;
        if (size != HeaderBytes) {
            log_close_file(next);
            return InvalidLog;
        }
        if ((err = finish(&data))) {
            log_close_file(next);
            return fault = err;
        }
        segment++;
        end = HeaderBytes;
        data = next;
    }
    row->file = segment;
    row->end = end + n;
    row->stored = n;
    row->reserved = 0;
    row->check = checksum(row);
    int err = n ? log_write_at(data, end, raw, n) : 0;
    if (!err)
        err = log_write_at(directory, index_at(rows), row, sizeof *row);
    if (err) {
        int a = log_trim(directory, index_at(rows)), b = n ? log_trim(data, end) : 0;
        if (a || b)
            fault = a ? a : b;
        return err;
    }
    rows++;
    end += n;
    return 0;
}
int journal_clear(void) {
    if (fault)
        return fault;
    /* All filenames and headers must match this app before truncating.
       Leave valid empty files for reuse. Never delete by wildcard. */
    int err = 0;
    for (uint32_t i = 1; i < segment; i++) {
        uint32_t size;
        LogFile fd;
        if ((err = log_open_file(&fd, i, false, &size)))
            return fault = err;
        err = log_trim(fd, HeaderBytes);
        int closeErr = log_close_file(fd);
        if (err || closeErr)
            return fault = err ? err : closeErr;
    }
    if ((err = log_trim(data, HeaderBytes)) || (err = log_trim(directory, HeaderBytes)))
        return fault = err;
    if ((err = journal_close()))
        return fault = err;
    unsigned count;
    return journal_open(&count);
}
