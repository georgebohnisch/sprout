#ifndef PINK_JOURNAL_H
#define PINK_JOURNAL_H
#include "activity.h"
/* File zero contains fixed-size entries. Positive file numbers contain raw
   body bytes. The File Manager backend only opens our private local files. */
typedef int16_t LogFile;
int log_open_file(LogFile *fd, uint32_t file, bool create, uint32_t *size);
int log_read_at(LogFile fd, uint32_t offset, void *data, uint32_t n);
int log_write_at(LogFile fd, uint32_t offset, const void *data, uint32_t n);
int log_trim(LogFile fd, uint32_t length);
int log_close_file(LogFile fd);

int journal_open(unsigned *count);
int journal_close(void);
int journal_rows(unsigned first, unsigned n, LogRow *out);
int journal_read(const LogRow *row, unsigned offset, void *dest, unsigned length);
int journal_add(LogRow *row, const void *raw, unsigned n);
int journal_clear(void);
#endif
