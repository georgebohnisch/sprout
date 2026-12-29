#ifndef EXTRA_TOOLS_H
#define EXTRA_TOOLS_H
#ifndef KIT_HTTPS
#error Requires the authenticated transport
#endif
#include "glue.h"
bool foreground_windows(WindowPeek *windows, Str255 owner, Handle *params);
void inspect_window(Call *c, Output *out);
void file_tool(Call *c, Output *out);
void os_error(Output *out, const char *reason, int err);
OSErr copy_fork(FSSpec *src, FSSpec *dst, bool resource, int32_t bytes);
OSErr compare_fork(FSSpec *src, FSSpec *dst, bool resource, int32_t bytes, bool *equal);
void system_info(Output *out);
#endif
