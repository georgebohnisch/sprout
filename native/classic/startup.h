#ifndef CLASSIC_MCP_STARTUP_H
#define CLASSIC_MCP_STARTUP_H
#include <stdbool.h>
#include <Multiverse.h>

enum {
    StartupConflict = -210,
    StartupManual = -211,
    StartupUnsafe = -212,
    StartupTooMany = -213,
    StartupChanged = -214
};
typedef struct {
    bool enabled;
    OSErr problem;
} StartupSetting;

/* Operation is -1 for inspection, 0 for off or 1 for on. Read the actual
   state again after a change, including when the File Manager returns an error. */
StartupSetting startup_setting(int operation);
#endif
