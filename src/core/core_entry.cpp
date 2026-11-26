// flowstate_core's entry: the C table (flowstate/abi.h) with its stamps, and a guard on every
// entry point so no exception crosses into the shell.
#include <exception>

#include <maxversion.h>

#include "core.h"
#include "flowstate_core_stamp.h"  // generated: FLOWSTATE_CORE_BUILD_TIME

namespace fscore {

namespace {
const FsHostApi* g_host = nullptr;
}

const FsHostApi* Host() { return g_host; }
void SetHost(const FsHostApi* host) { g_host = host; }

void Log(const std::wstring& text, bool listener) {
    if (g_host && g_host->log) g_host->log(g_host->ctx, text.c_str(), listener ? 1 : 0);
}

}  // namespace fscore

namespace {

const char kBuild[] = "flowstate_core built " FLOWSTATE_CORE_BUILD_TIME;

void Report(const char* where, const char* what) noexcept {
    try {
        std::wstring text = L"flowstate core: exception in ";
        for (const char* c = where; *c; ++c) text.push_back(static_cast<wchar_t>(*c));
        text += L": ";
        for (const char* c = what; *c; ++c) text.push_back(static_cast<wchar_t>(*c));
        fscore::Log(text, true);
    } catch (...) {
    }
}

template <class R, class F>
R Guarded(const char* where, R fallback, F&& f) noexcept {
    try {
        return f();
    } catch (const std::exception& e) {
        Report(where, e.what());
    } catch (...) {
        Report(where, "unknown exception");
    }
    return fallback;
}

int Initialize(const FsHostApi* host) noexcept {
    return Guarded("initialize", 1, [&] {
        if (!host || host->version != FLOWSTATE_HOST_API_VERSION) return 1;
        fscore::SetHost(host);
        return 0;
    });
}

void Shutdown() noexcept {
    Guarded("shutdown", 0, [] {
        fscore::ForgetDialogTemplates();
        fscore::SetHost(nullptr);
        return 0;
    });
}

int Describe(void* object, FsPanelSink sink) noexcept {
    return Guarded("describe", 0, [&] { return fscore::Describe(static_cast<ReferenceTarget*>(object), sink); });
}

int PaintRow(const FsRowPaint* paint) noexcept {
    return Guarded("paintRow", 0, [&] { return paint ? fscore::PaintRow(*paint) : 0; });
}

const FsCoreApi kApi = {
    FLOWSTATE_CORE_API_VERSION,
    kBuild,
    MAX_VERSION_MAJOR,
    _MSC_FULL_VER,
    FLOWSTATE_HOST_API_VERSION,
    _ITERATOR_DEBUG_LEVEL,
    &Initialize,
    &Shutdown,
    &Describe,
    &PaintRow,
};

}  // namespace

extern "C" FLOWSTATE_CORE_EXPORT const FsCoreApi* flowstate_core_api(void) { return &kApi; }
