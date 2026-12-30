#ifndef CLASSIC_TOOL_WORKSPACE_H
#define CLASSIC_TOOL_WORKSPACE_H
#include "glue.h"
#ifdef CLASSIC_MCP
#include "../classic/inventory.h"
#endif

#ifdef KIT_HTTPS
enum { SearchCapacity = 64, PathBytes = 256 };
typedef struct {
    char path[PathBytes];
    FInfo finder;
    int32_t data, resources;
} SearchHit;
#endif

/* One synchronous tool owns these bytes until its reply is emitted. pump()
   processes Toolbox events but never dispatches another tool. In particular,
   edit_text consumes its data fork before the resource fork copy reuses data.
   Staged uploads keep only their file descriptor and offsets across calls. */
typedef union {
    uint8_t data[KitBlock + 1]; /* extra terminator for text */
#ifdef KIT_HTTPS
    SearchHit hits[SearchCapacity];
#endif
#ifdef CLASSIC_MCP
    CaptureBuffer capture;
    Inventory inventory;
#endif
} ToolWorkspace;
_Static_assert((int)kChunk == (int)KitBlock, "fork block size mismatch");
_Static_assert(sizeof(ToolWorkspace) <= KitBlock + 4, "tool workspace exceeded 32 KiB plus alignment");
extern ToolWorkspace tool_work;
#endif
