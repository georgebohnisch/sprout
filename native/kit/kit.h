#ifndef NATIVE_KIT_H
#define NATIVE_KIT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef CLASSIC_MCP
#include "../classic/activity.h"
#include "../classic/modal.h"
#endif

/* One synchronous request at a time. The sink owns framing and must discard an
   unfinished result if the call fails (e.g. consent revoked during capture). */
enum { KitLimit = 49152, KitBlock = 32768, KitMaxFile = 128 * 1024 * 1024 };
typedef bool (*WriteBytes)(void *context, const void *bytes, size_t count);
typedef struct {
    WriteBytes write;
    void *context;
    bool failed;
#ifdef CLASSIC_MCP
    unsigned after_action; /* Pending observation. The acknowledgement opened content. */
#endif
} Output;

/* Retro68's small printf consumes only the high word for %llu. */
static inline const char *decimal64(char digits[21], uint64_t value) {
    char *p = digits + 21;
    *--p = 0;
    do {
        *--p = '0' + value % 10;
        value /= 10;
    } while (value);
    return p;
}

static inline const char *json_bool(bool value) {
    return value ? "true" : "false";
}
#ifndef KIT_HTTPS
bool kit_remote(char *input, size_t length, Output *out);
#endif
#ifdef KIT_OFFLINE
/* Only the isolated, network-free executable links this interface. */
bool bench_consent(void);
bool kit_fixture(char *input, size_t length, Output *out);
#endif
/* Permanent journal IDs. Never reuse or renumber a released item. */
enum ToolID {
    T_Targets = 0,
    T_Ping = 1,
    T_Heartbeat = 2,
    T_AboutMac = 3,
    T_Screen = 4,
    T_Processes = 5,
    T_Windows = 6,
    T_FrontWindow = 7,
    T_Menus = 8,
    T_MenuItems = 9,
    T_MenuSelect = 10,
    T_Move = 11,
    T_Click = 12,
    T_Drag = 13,
    T_Key = 14,
    T_TypeText = 15,
    T_GetClip = 16,
    T_SetClip = 17,
    T_Launch = 18,
    T_Activate = 19,
    T_QuitApp = 20,
    T_AppleEventTool = 21,
    T_OpenDocument = 22,
    T_Volumes = 23,
    T_Folder = 24,
    T_CreateFolder = 25,
    T_ReadText = 26,
    T_WriteText = 27,
    T_Upload = 28,
    T_Download = 29,
#ifdef KIT_HTTPS
    T_WaitWindow = 30,
    T_WaitDialog = 31,
    T_Controls = 32,
    T_Search = 33,
    T_MoveFile = 34,
    T_RenameFile = 35,
    T_CopyFile = 36,
    T_System = 37,
#ifdef CLASSIC_MCP
    T_WaitVolume = 38,
    T_Network = 39,
    T_ExecuteScript = 40,
    T_Dictionary = 41,
    T_Extensions = 42,
    T_ControlPanels = 43,
    T_ScriptingAdditions = 44,
    T_Fonts = 45,
    T_ClickControl = 46,
    T_DialogText = 47,
    T_WaitProcess = 48,
    T_WaitFile = 49,
    T_WaitScreen = 50,
    T_MenuState = 51,
    T_FileInfo = 52,
    T_Resources = 53,
    T_Resource = 54,
    T_AppInfo = 55,
    T_EditText = 56,
    T_Compare = 57,
    T_FrontState = 58,
    T_Status = 59,
#endif
#endif
    ToolCount
};
enum Field {
    FNone,
    X,
    Y,
    Width,
    Height,
    Step,
    Menu,
    Item,
    Clicks,
    X1,
    Y1,
    X2,
    Y2,
    KeyName,
    Modifiers,
    Text,
    Path,
    Creator,
    Name,
    App,
    Event,
    Offset,
    Length,
    Overwrite,
    Filename,
    MacBinary,
    FileType,
    Data,
    Total,
    Target,
    Owner,
    Title,
    TimeoutMs,
    NamePattern,
    Extension,
    Depth,
    Limit,
    SourcePath,
    DestPath,
    LeafName,
#ifdef CLASSIC_MCP
    VolumeState,
    PreviousNames,
    ScriptSource,
    Detailed,
    Label, ProcessState, FileState, StableMs, ScreenWindow, ScreenMode, ScreenToken,
    ResourceType, ResourceID, OldText, NewText, MaxWidth, AfterAction,
#endif
    FieldCount
};
typedef struct {
    const char *name, *description;
    bool read, destructive, openWorld;
    int fields[13]; /* positive = required, negative = optional */
} Tool;
extern const Tool tools[ToolCount];
struct yyjson_val;
/* Return ToolCount for an unknown name, including a name with embedded NUL. */
enum ToolID tool_id(struct yyjson_val *name);
typedef struct {
    enum ToolID id;
    char *s[FieldCount]; /* Mac Roman, or ASCII base64 for Data */
    uint32_t n[FieldCount];
    bool present[FieldCount];
#ifdef CLASSIC_MCP
    const void *edit_file; /* Only set by edit_text. Original HFileInfo until the staged save ends. */
    struct yyjson_val *previous; /* borrowed from this request's parser arena */
#endif
} Call;

#ifdef CLASSIC_MCP
enum { MaxVolumes = 128, MaxInventory = 32 };
static inline bool inventory_tool(enum ToolID t) {
    return t >= T_Extensions && t <= T_Fonts;
}
void activity_upload(const Call *call, const char *encoded_id);
void wait_for_volume(Call *, Output *);
void network_info(Output *);
void execute_applescript(Call *, Output *);
void script_dictionary(Call *, Output *);
enum { AfterNone, AfterFront, AfterScreen };
void action_result(Call *, Output *, const void *, size_t);
enum { ScreenRGB, ScreenMono, ScreenIndexed };
/* One row of source pixels and its working data share ToolWorkspace with
   file transfers. The indexed path keeps the original display indices. */
enum { CaptureWidth = 4096 };
typedef struct {
    union {
        uint8_t index[CaptureWidth];
        uint32_t pixel[CaptureWidth];
    } source;
    uint16_t rgb555[CaptureWidth];
    uint8_t palette[256][3], used[256];
    bool indexed;
} CaptureBuffer;
void capture_screen(Call *, Output *, CaptureBuffer *);
void wait_for_item(Call *, Output *);
void developer_tool(Call *, Output *, uint8_t *work);
void menu_state(Call *, Output *);
const char *control_point(Call *, bool verify);
void front_state(Call *, Output *, uint8_t *buffer);
size_t sampled_menus(uint8_t *dest, size_t capacity, bool *truncated);
void dialog_text(Call *, Output *, uint8_t *buffer);
bool screen_window(Call *, int *x, int *y, int *width, int *height);
void png_options(int mode);
uint32_t png_bytes(void);
bool png_line(Output *, const CaptureBuffer *, unsigned, unsigned, unsigned);
#endif
bool emit(Output *, const void *, size_t);
bool puts_json(Output *, const char *);
bool begin_content(Output *);
bool print_json(Output *, const char *, ...) __attribute__((format(printf, 2, 3)));
bool escape_mac(Output *, const void *, size_t);
bool quote_mac(Output *, const void *, size_t);
void text_result(Output *, const void *, size_t, bool);
void error_result(Output *, const char *);
bool to_mac(char *, size_t);
bool private_leaf(const char *, size_t);
bool key_codes(const char *, const char *, int *, int *);
void run_tool(Call *, Output *);
bool kit_live(void);
void yield_tool(void);

typedef struct {
    Output *out;
    uint8_t carry[3];
    int used;
} Encoder;
bool base64_add(Encoder *, const uint8_t *, size_t);
bool base64_end(Encoder *);
bool decode64(char *, size_t *);
typedef struct {
    uint8_t kind[4], creator[4];
    uint32_t data, resources, flags;
} ForkInfo;
uint32_t pad128(uint32_t);
bool macbinary_parse(const uint8_t *, uint32_t, ForkInfo *);
bool macbinary_header(uint8_t *, const char *, const ForkInfo *);
#ifndef CLASSIC_MCP
bool png_packet(Output *, const uint8_t *, size_t, bool);
#endif
void png_reset(void);
#endif
