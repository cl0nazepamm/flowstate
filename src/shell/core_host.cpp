// The core's lifecycle (core_host.h). The hot layout loads flowstate_core.dll through the
// shadow-copy loader and replaces it when the DLL changes on disk: load and check the new core
// while the old one stays bound, then, on 3ds Max's main thread (every core call runs there), shut
// the old core down, initialize the new one and free the old module. Any failure before the swap
// leaves the old core bound. The static layout binds the core linked into FlowState.gup once.
#include "core_host.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <utility>

#include <maxversion.h>

#ifdef FLOWSTATE_HOT_CORE
#include "core_loader.h"
#endif

namespace fsshell {

namespace {

#ifdef FLOWSTATE_HOT_CORE
constexpr bool kHotLayout = true;
#else
constexpr bool kHotLayout = false;
#endif

const FsCoreApi* g_bound = nullptr;
int g_depth = 0;
HostHooks g_hooks;

struct Record {
    std::string build, source, origin, shadow, sourceTime, lastError, loadedAt;
    int reloads = 0;
#ifdef FLOWSTATE_HOT_CORE
    loader::Module module;  // the bound core's mapping
#endif
};
Record g_record;

std::wstring Wide(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(length > 0 ? length : 0), L'\0');
    if (length > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &out[0], length);
    return out;
}

void Log(const std::string& text, bool listener) {
    if (g_hooks.log) g_hooks.log(Wide(text).c_str(), listener);
}

std::string Now() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
    return buf;
}

// ---- the host table ---------------------------------------------------------------------------
void HostLog(void*, const wchar_t* text, int listener) {
    if (g_hooks.log && text) g_hooks.log(text, listener != 0);
}

void HostPanelChanged(void*) {
    if (g_hooks.panelChanged) g_hooks.panelChanged();
}

const FsHostApi* HostApi() {
    static const FsHostApi api = {FLOWSTATE_HOST_API_VERSION, nullptr, &HostLog, &HostPanelChanged};
    return &api;
}

// ---- swap -------------------------------------------------------------------------------------
// `next` is loaded and checked but not initialized. Shuts the bound core down, initializes `next`
// and binds it. When `next` refuses, the previous core is initialized again.
bool Swap(const FsCoreApi* next, std::string& error) {
    const FsCoreApi* previous = g_bound;
    if (previous) {
        previous->shutdown();
        g_bound = nullptr;
    }
    if (next->initialize(HostApi()) == 0) {
        g_bound = next;
        return true;
    }
    error = "the new flowstate core failed to initialize";
    if (previous) {
        if (previous->initialize(HostApi()) == 0) {
            g_bound = previous;
            error += "; the previous core was initialized again and stays bound";
        } else {
            error += "; the previous core would not initialize again either, so no core is bound";
        }
    }
    return false;
}

void RecordBound(const FsCoreApi& api) {
    g_record.build = api.build ? api.build : "";
    g_record.loadedAt = Now();
    g_record.lastError.clear();
}

#ifdef FLOWSTATE_HOT_CORE
const int kModuleAnchor = 0;  // an address inside this .gup

loader::Expectation ThisShell() {
    return {FLOWSTATE_CORE_API_VERSION, FLOWSTATE_HOST_API_VERSION, MAX_VERSION_MAJOR, _MSC_FULL_VER, _ITERATOR_DEBUG_LEVEL};
}

loader::Source ResolveSource() { return loader::ResolveSource(loader::ModuleDirectory(&kModuleAnchor)); }

void RecordModule(const loader::Module& m, loader::Origin origin) {
    g_record.source = loader::ToUtf8(m.source);
    g_record.origin = loader::OriginName(origin);
    g_record.shadow = loader::ToUtf8(m.shadow);
    g_record.sourceTime = loader::FormatFileTime(m.sourceTime);
}

// ---- auto reload: watch the source DLL ----------------------------------------------------------
UINT_PTR g_watchTimer = 0;
FILETIME g_seenTime{};    // a changed write time seen on the previous tick
FILETIME g_failedTime{};  // a write time whose load failed: wait for the next build

bool SameTime(const FILETIME& a, const FILETIME& b) {
    return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime;
}

void CALLBACK WatchProc(HWND, UINT, UINT_PTR, DWORD) {
    if (g_depth > 0) return;
    const loader::Source source = ResolveSource();
    FILETIME now{};
    if (!loader::SourceTime(source.path, now)) return;
    if (g_record.module.handle && SameTime(now, g_record.module.sourceTime)) return;  // what is loaded
    if (SameTime(now, g_failedTime)) return;
    // Wait for two ticks with the same time and a closed file: the linker is done.
    if (!SameTime(now, g_seenTime) || !loader::SourceSettled(source.path)) {
        g_seenTime = now;
        return;
    }
    const std::string result = CoreReload();
    const bool busy = result.rfind("error: CORE_BUSY", 0) == 0;
    if (result.rfind("error:", 0) == 0 && !busy) g_failedTime = now;  // CORE_BUSY tries again next tick
    if (!busy) Log("flowstate: " + result, true);
}

void Watch(bool on) {
    if (on && !g_watchTimer) {
        g_watchTimer = SetTimer(nullptr, 0, 400, &WatchProc);
    } else if (!on && g_watchTimer) {
        KillTimer(nullptr, g_watchTimer);
        g_watchTimer = 0;
    }
}
#endif

}  // namespace

const FsCoreApi* Core() { return g_bound; }

CoreCall::CoreCall() { ++g_depth; }
CoreCall::~CoreCall() { --g_depth; }

bool CoreStart(const HostHooks& hooks, std::string& error) {
    g_hooks = hooks;
#ifdef FLOWSTATE_HOT_CORE
    using namespace loader;
    const Source source = ResolveSource();
    g_record.source = ToUtf8(source.path);
    g_record.origin = OriginName(source.origin);
    // A plug-in that points at a build folder is a development install: follow rebuilds, and
    // keep watching even when this first load fails, so a fixed build is picked up.
    Watch(source.origin != Origin::Default);
    const std::wstring directory = ShadowDirectory();
    SweepShadows(directory, L"");
    Module module;
    Failure failure;
    if (!Load(source.path, directory, ThisShell(), module, failure)) {
        error = failure.message;
        g_record.lastError = error;
        return false;
    }
    if (!Swap(module.api, error)) {
        g_record.lastError = error;
        Unload(module);
        return false;
    }
    RecordBound(*module.api);
    RecordModule(module, source.origin);
    g_record.module = std::exchange(module, Module{});
    return true;
#else
    const FsCoreApi* api = flowstate_core_api();
    if (!api) {
        error = "the linked flowstate core returned no table";
    } else if (!Swap(api, error)) {
        // `error` is set
    } else {
        RecordBound(*api);
        g_record.source = "linked into FlowState.gup";
        g_record.origin = "static";
        return true;
    }
    g_record.lastError = error;
    return false;
#endif
}

void CoreStop() {
    // 3ds Max is shutting down. A hot core stays mapped until the process exits; the next start
    // sweeps its copy.
#ifdef FLOWSTATE_HOT_CORE
    Watch(false);
#endif
    if (const FsCoreApi* api = g_bound) {
        CoreCall call;
        api->shutdown();
    }
    g_bound = nullptr;
}

std::string CoreReload() {
#ifndef FLOWSTATE_HOT_CORE
    return "error: CORE_STATIC: this FlowState.gup links its core statically (FLOWSTATE_HOT_CORE=OFF)";
#else
    using namespace loader;
    const auto started = std::chrono::steady_clock::now();
    if (g_depth > 0)
        return "error: CORE_BUSY: a flowstate core call is in progress (depth " + std::to_string(g_depth) + ")";
    const std::string previousBuild = g_bound ? g_record.build : std::string("(none)");
    const std::string kept = g_bound ? "; the previous core stays loaded" : "; no core is loaded";

    // 1. Load and check, while the old core stays bound.
    const Source source = ResolveSource();
    const std::wstring directory = ShadowDirectory();
    SweepShadows(directory, g_record.module.shadow);
    Module next;
    Failure failure;
    if (!Load(source.path, directory, ThisShell(), next, failure)) {
        g_record.lastError = failure.message;
        return "error: " + failure.code + ": " + failure.message + kept;
    }

    // 2. Swap on this (the main) thread.
    std::string error;
    if (!Swap(next.api, error)) {
        Unload(next);
        if (!g_bound) {
            Module retired = std::exchange(g_record.module, Module{});
            Unload(retired);
        }
        g_record.lastError = error;
        return "error: CORE_LOAD_FAILED: " + error;
    }
    Module retired = std::exchange(g_record.module, std::exchange(next, Module{}));
    RecordBound(*g_record.module.api);
    RecordModule(g_record.module, source.origin);
    ++g_record.reloads;
    Unload(retired);  // FreeLibrary(old) and delete its copy
    if (g_hooks.panelChanged) g_hooks.panelChanged();
    const long long ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    return "reloaded in " + std::to_string(ms) + " ms: " + previousBuild + " -> " + g_record.build;
#endif
}

std::string CoreInfo() {
    std::string out;
    out += std::string("layout: ") +
           (kHotLayout ? "hot core (shadow-copied flowstate_core.dll)" : "static (core linked into FlowState.gup)") + "\n";
    out += g_bound ? "core: " + g_record.build + " (bound at " + g_record.loadedAt + ")\n" : std::string("core: not loaded\n");
    out += "source: " + g_record.source + " (" + g_record.origin +
           (g_record.sourceTime.empty() ? "" : ", modified " + g_record.sourceTime) + ")\n";
    if (kHotLayout) out += "shadow: " + g_record.shadow + "\n";
    out += "reloads: " + std::to_string(g_record.reloads) +
           (g_record.lastError.empty() ? std::string() : ", last error: " + g_record.lastError) + "\n";
    return out;
}

}  // namespace fsshell
