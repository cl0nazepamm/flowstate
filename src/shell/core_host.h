#pragma once
// The core's lifecycle inside FlowState.gup. With FLOWSTATE_HOT_CORE the core is
// flowstate_core.dll, loaded from a shadow copy and replaced when a rebuild changes it on disk;
// otherwise the core is linked into the .gup and bound once. No 3ds Max SDK here.
#include <string>

#include "flowstate/abi.h"

namespace fsshell {

// What the shell supplies to the host table: the two services of FsHostApi.
struct HostHooks {
    void (*log)(const wchar_t* text, bool listener) = nullptr;
    void (*panelChanged)() = nullptr;  // also called after every successful reload
};

// Loads (or binds) the core and initializes it. False leaves no core bound; the plug-in runs
// without one, on its built-in panel.
bool CoreStart(const HostHooks& hooks, std::string& error);
void CoreStop();

// The bound core, or null.
const FsCoreApi* Core();

// Held around every call into the core: a reload waits until no call is on the stack.
class CoreCall {
public:
    CoreCall();
    ~CoreCall();
    CoreCall(const CoreCall&) = delete;
    CoreCall& operator=(const CoreCall&) = delete;
};

// Loads the core again now. The text says what happened ("reloaded in 12 ms: ..." or "error: ...").
std::string CoreReload();
// Layout, build stamp, source path and reload count, one per line.
std::string CoreInfo();

}  // namespace fsshell
