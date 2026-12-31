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
/* bytes reports the HTTP body size. Only uploads store a metadata summary. */
static bool valid_size(const LogRow *r, unsigned size) {
    return size <= KitLimit && r->bytes <= KitLimit &&
           (!size || size == r->bytes || (r->kind == LogToolBase + T_Upload && r->bytes));
}
static bool valid_row(const LogRow *r, unsigned ordinal) {
    /* Newer clients can add tools without changing the record layout. */
    return r->file && r->file <= ordinal + 1 && valid_size(r, r->stored) &&
           r->diagnostic < ErrorBytes &&
           (!r->diagnostic || r->result >= LogInvalid) &&
           r->end >= (uint32_t)HeaderBytes + r->stored + r->diagnostic && r->end <= LOG_FILE_MAX &&
           r->result <= LogFailed && r->check == checksum(r);
}
int journal_rows(unsigned first, unsigned n, LogRow *out) {
    if (directory == -1 || first > rows || n > rows - first)
        return InvalidLog;
    int err = log_read_at(directory, index_at(first), out, n * sizeof *out);
    if (err)
        return err;
    for (unsigned i = 0; i < n; i++) {
        const LogRow *r = out + i;
        if (!valid_row(r, first + i))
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
    if (size < HeaderBytes)
        return fault = InvalidLog;
    uint32_t indexSize = size;
    rows = (size - HeaderBytes) / sizeof(LogRow);
    /* A crash can leave one torn final write. Check its predecessor before
       shortening either file. Never turn an I/O or header error into a trim. */
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        LogRow last = {0};
        if (rows && (fault = log_read_at(directory, index_at(rows - 1), &last, sizeof last)))
            return fault;
        if (!rows || valid_row(&last, rows - 1)) {
            segment = rows ? last.file : 1;
            end = rows ? last.end : HeaderBytes;
            fault = log_open_file(&data, segment, !rows, &size);
            if (fault)
                return fault;
            if (size >= end) {
                if (indexSize != index_at(rows))
                    fault = log_trim(directory, index_at(rows));
                if (!fault && size > end)
                    fault = log_trim(data, end);
                if (!fault)
                    *count = rows;
                return fault;
            }
            if ((fault = finish(&data)))
                return fault;
        }
        if (!rows || attempt || indexSize != index_at(rows))
            return fault = InvalidLog;
        --rows;
    }
    return fault = InvalidLog;
}
static int read_data(const LogRow *row, uint32_t at, void *dest, unsigned length) {
    if (at < HeaderBytes || at > row->end || length > row->end - at || row->check != checksum(row))
        return InvalidLog;
    LogFile fd = data;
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
int journal_read(const LogRow *row, unsigned offset, void *dest, unsigned length) {
    if (!row || !row->stored || offset > row->stored || length > row->stored - offset)
        return InvalidLog;
    return read_data(row, row->end - row->stored + offset, dest, length);
}
int journal_diagnostic(const LogRow *row, char dest[ErrorBytes]) {
    if (!row || !row->diagnostic || row->diagnostic >= ErrorBytes)
        return InvalidLog;
    dest[row->diagnostic] = 0;
    return read_data(row, row->end - row->stored - row->diagnostic, dest, row->diagnostic);
}
/* Keep the 28-byte PML1 index and the original end - stored body offset.
   Old readers skip the prefix. Old entries have a zero reserved word.
   Commit both parts before the index so recovery discards a partial pair. */
int journal_add(LogRow *row, const void *raw, unsigned n, const char *reason) {
    size_t prefix = reason ? strlen(reason) : 0;
    if (prefix >= ErrorBytes || (prefix && row->result < LogInvalid))
        return InvalidLog;
    if (fault)
        return fault;
    if (!valid_size(row, n) || (n && !raw))
        return InvalidLog;
    if (index_at(rows) > INT32_MAX - sizeof(LogRow))
        return Full;
    uint32_t total = n + prefix;
    if (total > LOG_FILE_MAX - HeaderBytes)
        return Full;
    if (total > LOG_FILE_MAX - end) {
        uint32_t size;
        LogFile next;
        int err = log_open_file(&next, segment + 1, true, &size);
        if (err)
            return err;
        /* This validated segment can contain an unindexed first write left
           behind by an interruption at rollover. No committed row uses it. */
        if (size != HeaderBytes && (err = log_trim(next, HeaderBytes))) {
            log_close_file(next);
            return err;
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
    row->end = end + total;
    row->stored = n;
    row->diagnostic = prefix;
    row->check = checksum(row);
    int err = prefix ? log_write_at(data, end, reason, prefix) : 0;
    if (!err && n)
        err = log_write_at(data, end + prefix, raw, n);
    if (!err)
        err = log_write_at(directory, index_at(rows), row, sizeof *row);
    if (err) {
        int a = log_trim(directory, index_at(rows)), b = total ? log_trim(data, end) : 0;
        if (a || b)
            fault = a ? a : b;
        return err;
    }
    rows++;
    end += total;
    return 0;
}
/* User-confirmed reset is also the recovery path for a faulted index.
   Validate ownership of the index and contiguous segments before changing
   anything. Re-open each by number, never touch arbitrary or foreign files. */
int journal_clear(void) {
    int err = journal_close();
    if (err)
        return fault = err;
    uint32_t size, last = 0;
    if ((err = log_open_file(&directory, 0, false, &size)))
        return fault = err;
    for (;;) {
        LogFile fd;
        err = log_open_file(&fd, last + 1, false, &size);
        if (err == -43) /* fnfErr: normal end of the sequence */
            break;
        if (err || (err = log_close_file(fd)))
            return fault = err;
        ++last;
    }
    if ((err = log_trim(directory, HeaderBytes)))
        return fault = err;
    rows = 0;
    for (uint32_t i = last; i; --i) {
        LogFile fd;
        if ((err = log_open_file(&fd, i, false, &size)))
            return fault = err;
        err = log_trim(fd, HeaderBytes);
        int closeErr = log_close_file(fd);
        if (err || closeErr)
            return fault = err ? err : closeErr;
    }
    if ((err = journal_close()))
        return fault = err;
    unsigned count;
    return journal_open(&count);
}
