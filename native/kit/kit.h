#ifndef NATIVE_KIT_H
#define NATIVE_KIT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef CLASSIC_MCP
#include "../classic/activity.h"
#endif

/* One synchronous request at a time. The sink owns framing and must discard an
   unfinished result if the call fails (e.g. consent revoked during capture). */
enum { KitLimit = 49152, KitBlock = 32768, KitMaxFile = 128 * 1024 * 1024 };
typedef bool (*WriteBytes)(void *context, const void *bytes, size_t count);
typedef struct {
    WriteBytes write;
    void *context;
    bool failed;
} Output;
#ifndef KIT_HTTPS
bool kit_remote(char *input, size_t length, Output *out);
#endif
#ifdef KIT_OFFLINE
/* Only the isolated, network-free executable links this interface. */
bool bench_consent(void);
bool kit_fixture(char *input, size_t length, Output *out);
#endif
enum ToolID {
    T_Targets,
    T_Ping,
    T_Heartbeat,
    T_AboutMac,
    T_Screen,
    T_Processes,
    T_Windows,
    T_FrontWindow,
    T_Menus,
    T_MenuItems,
    T_MenuSelect,
    T_Move,
    T_Click,
    T_Drag,
    T_Key,
    T_TypeText,
    T_GetClip,
    T_SetClip,
    T_Launch,
    T_Activate,
    T_QuitApp,
    T_AppleEventTool,
    T_OpenDocument,
    T_Volumes,
    T_Folder,
    T_CreateFolder,
    T_ReadText,
    T_WriteText,
    T_Upload,
    T_Download,
#ifdef KIT_HTTPS
    T_WaitWindow,
    T_WaitDialog,
    T_Controls,
    T_Search,
    T_MoveFile,
    T_RenameFile,
    T_CopyFile,
    T_System,
#ifdef CLASSIC_MCP
    T_WaitVolume,
    T_Network,
    T_ExecuteScript, /* Append only. Tool numbers are stored in the on-disk journal. */
    T_Dictionary,
    T_Extensions,
    T_ControlPanels,
    T_ScriptingAdditions,
    T_Fonts,
    T_ClickControl, T_DialogText, T_WaitProcess, T_WaitFile, T_WaitScreen, T_MenuState,
    T_FileInfo, T_Resources, T_Resource, T_AppInfo, T_EditText, T_Compare,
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
    ResourceType, ResourceID, OldText, NewText,
#endif
    FieldCount
};
typedef struct {
    const char *name, *description;
    bool read, destructive;
    int fields[12]; /* positive = required, negative = optional */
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
void wait_for_volume(Call *, Output *);
void network_info(Output *);
void execute_applescript(Call *, Output *);
void script_dictionary(Call *, Output *);
enum { ScreenRGB, ScreenMono, ScreenIndexed };
void capture_screen(Call *, Output *, uint16_t *line);
void wait_for_item(Call *, Output *);
void developer_tool(Call *, Output *, uint8_t *work);
void menu_state(Call *, Output *);
const char *control_point(Call *, bool verify);
void dialog_text(Call *, Output *, uint8_t *buffer);
bool screen_window(Call *, int *x, int *y, int *width, int *height);
void png_options(int mode);
uint32_t png_bytes(void);
bool png_line(Output *, const uint16_t *, unsigned, unsigned, unsigned);
#endif
bool emit(Output *, const void *, size_t);
bool puts_json(Output *, const char *);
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
bool png_packet(Output *, const uint8_t *, size_t, bool);
void png_reset(void);
#endif
