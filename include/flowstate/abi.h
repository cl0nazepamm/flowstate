#pragma once
// The boundary between FlowState.gup (the shell) and flowstate_core.dll (the core).
//
// The shell is what 3ds Max keeps loaded: the plug-in classes, the action table, the hooks and
// the windows. The core decides what the parameter panel shows and how a row looks, and a rebuilt
// core replaces the bound one while 3ds Max runs.
//
// Only C types cross: ints, UTF-16 text that stays valid for the duration of the call, and opaque
// pointers to objects 3ds Max or Windows owns (IParamBlock2, ReferenceTarget, HDC, HFONT). No STL
// object, exception or C++ object owned by one side is handed to the other. Every entry point runs
// on 3ds Max's main thread.
//
// Changing this header means a new shell and a 3ds Max restart, so bump the versions with it.
#include <cstddef>
#include <cstdint>

#define FLOWSTATE_CORE_API_VERSION 1
#define FLOWSTATE_HOST_API_VERSION 1

extern "C" {

// Services of the shell. One table, bound for the lifetime of the process.
struct FsHostApi {
    int version;  // FLOWSTATE_HOST_API_VERSION
    void* ctx;

    // A line in Max.log, and in the MAXScript listener when `listener` is nonzero.
    void (*log)(void* ctx, const wchar_t* text, int listener);
    // What describe() or paintRow() would answer changed: gather the open panel again.
    void (*panelChanged)(void* ctx);
};

// ---- the parameter panel -----------------------------------------------------------------------
enum FsRowKind {
    kFsRowNumber = 0,  // a spinner: typed and dragged
    kFsRowToggle = 1,  // a checkbox
    kFsRowChoice = 2,  // radio buttons: one of FsRow::choices
};

enum FsRowFlags {
    kFsRowDisabled = 1,  // another parameter turns this one off; 3ds Max greys its control
};

enum FsSectionFlags {
    kFsSectionCollapsed = 1,  // closed until the user opens it
};

struct FsChoice {
    const wchar_t* label;
    int value;
};

// One rollout of a stack entry. The rows that follow belong to it.
struct FsSection {
    const wchar_t* title;
    const wchar_t* key;  // stable across sessions; unique within the stack entry
    unsigned flags;      // FsSectionFlags
};

struct FsRow {
    void* block;          // IParamBlock2*
    int param;            // ParamID
    int type;             // ParamType2
    int kind;             // FsRowKind
    unsigned flags;       // FsRowFlags
    const wchar_t* name;  // the parameter's fixed internal name: the shell keys favourites on it
    const wchar_t* label;
    const FsChoice* choices;  // kFsRowChoice
    int choiceCount;
};

struct FsPanelSink {
    void* ctx;
    void (*section)(void* ctx, const FsSection* section);
    void (*row)(void* ctx, const FsRow* row);
};

// Colours are COLORREF. `unit` is the pixel size of 100 design pixels at the panel's scale.
struct FsTheme {
    uint32_t background, label, value, accent, border, field, fieldHot;
    void* font;      // HFONT
    void* fontBold;  // HFONT
    int unit;
};

enum FsPaintState {
    kFsPaintHover = 1,
    kFsPaintEditing = 2,         // a type-in sits on the value field: leave the field's text out
    kFsPaintFavorite = 4,
    kFsPaintVisibilityMode = 8,  // the user is choosing which rows show
    kFsPaintHidden = 16,         // this row is one the user hid
};

struct FsRowPaint {
    void* dc;                       // HDC
    int left, top, right, bottom;   // the row
    int fieldLeft, fieldTop, fieldRight, fieldBottom;  // the value field inside it
    int kind;                       // FsRowKind
    unsigned flags;                 // FsRowFlags
    unsigned state;                 // FsPaintState
    const wchar_t* label;
    const wchar_t* value;           // the value as text
    int on;                         // kFsRowToggle: the current state
    const FsTheme* theme;
};

// Entry points of the core. The shell refuses a table whose frozen prefix does not match.
struct FsCoreApi {
    // ---- frozen prefix ----
    int version;             // FLOWSTATE_CORE_API_VERSION
    const char* build;       // build stamp
    int maxSdkVersion;       // MAX_VERSION_MAJOR the core was built against
    int msvcVersion;         // _MSC_FULL_VER
    int hostApiVersion;      // FLOWSTATE_HOST_API_VERSION the core requires
    int iteratorDebugLevel;  // _ITERATOR_DEBUG_LEVEL

    // ---- lifecycle ----
    int (*initialize)(const FsHostApi* host);  // 0 = ok
    void (*shutdown)(void);

    // ---- the parameter panel ----
    // Describes one stack entry (ReferenceTarget*: a modifier or a base object) as sections and
    // rows. Returns the number of rows; 0 means the core has nothing to say and the shell lists
    // the entry itself.
    int (*describe)(void* object, FsPanelSink sink);
    // Draws one row. Nonzero: drawn. Zero: the shell draws it.
    int (*paintRow)(const FsRowPaint* paint);
};

typedef const FsCoreApi* (*FsCoreApiFn)(void);

}  // extern "C"

#define FLOWSTATE_CORE_API_EXPORT "flowstate_core_api"
#if defined(FLOWSTATE_CORE_DLL)
#define FLOWSTATE_CORE_EXPORT __declspec(dllexport)
#else
#define FLOWSTATE_CORE_EXPORT
#endif
extern "C" FLOWSTATE_CORE_EXPORT const FsCoreApi* flowstate_core_api(void);
