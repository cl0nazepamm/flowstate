// The shadow-copy loader (core_loader.h). Shell code; no 3ds Max SDK.
#include "core_loader.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fsshell::loader {

namespace {

const wchar_t kShadowPrefix[] = L"flowstate_core-";

std::string ErrorText(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD length =
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, code, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::wstring text = length && buffer ? std::wstring(buffer, length) : std::wstring();
    if (buffer) LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ' || text.back() == L'.'))
        text.pop_back();
    return (text.empty() ? std::string("Windows error") : ToUtf8(text)) + " (error " + std::to_string(code) + ")";
}

std::wstring WithExtension(const std::wstring& path, const wchar_t* extension) {
    const size_t slash = path.find_last_of(L"\\/");
    const size_t dot = path.find_last_of(L'.');
    const bool hasExtension = dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash);
    return (hasExtension ? path.substr(0, dot) : path) + extension;
}

bool Exists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool IsSpace(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0xFEFF; }

std::wstring Trim(const std::wstring& text) {
    size_t begin = 0, end = text.size();
    while (begin < end && IsSpace(text[begin])) ++begin;
    while (end > begin && IsSpace(text[end - 1])) --end;
    std::wstring value = text.substr(begin, end - begin);
    if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"') value = value.substr(1, value.size() - 2);
    return value;
}

std::wstring FirstLine(const std::wstring& text) {
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find(L'\n', start);
        const std::wstring line = Trim(text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start));
        if (!line.empty()) return line;
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    return {};
}

bool IsAbsolute(const std::wstring& path) {
    return (path.size() >= 2 && path[1] == L':') || (!path.empty() && (path[0] == L'\\' || path[0] == L'/'));
}

std::wstring Join(const std::wstring& directory, const std::wstring& path) {
    if (IsAbsolute(path) || directory.empty()) return path;
    const wchar_t last = directory.back();
    return directory + (last == L'\\' || last == L'/' ? L"" : L"\\") + path;
}

std::wstring Environment(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length == 0) return {};
    std::wstring value(length, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), length);
    value.resize(written < length ? written : 0);
    return value;
}

std::wstring ReadText(const std::wstring& path) {
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) return {};
    const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE)
        return std::wstring(reinterpret_cast<const wchar_t*>(bytes.data() + 2), (bytes.size() - 2) / sizeof(wchar_t));
    const bool bom = bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
                     static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF;
    return FromUtf8(bom ? bytes.substr(3) : bytes);
}

std::wstring FullPath(const std::wstring& path) {
    const DWORD length = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (length == 0) return path;
    std::wstring full(length, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), length, full.data(), nullptr);
    if (written == 0 || written >= length) return path;
    full.resize(written);
    return full;
}

std::wstring ShadowName(unsigned long pid, unsigned long long tick, const wchar_t* extension) {
    return std::wstring(kShadowPrefix) + std::to_wstring(pid) + L"-" + std::to_wstring(tick) + extension;
}

// True for "flowstate_core-<pid>-<tick>.dll|.pdb"; `pid` is the process that made the copy.
bool IsShadowName(const std::wstring& name, unsigned long& pid) {
    const std::wstring prefix = kShadowPrefix;
    if (name.size() < prefix.size() + 7 || _wcsnicmp(name.c_str(), prefix.c_str(), prefix.size()) != 0) return false;
    const std::wstring extension = name.substr(name.size() - 4);
    if (_wcsicmp(extension.c_str(), L".dll") != 0 && _wcsicmp(extension.c_str(), L".pdb") != 0) return false;
    const std::wstring stamp = name.substr(prefix.size(), name.size() - prefix.size() - 4);
    const size_t dash = stamp.find(L'-');
    if (dash == std::wstring::npos || dash == 0 || dash + 1 == stamp.size()) return false;
    for (size_t i = 0; i < stamp.size(); ++i)
        if (i != dash && (stamp[i] < L'0' || stamp[i] > L'9')) return false;
    pid = std::wcstoul(stamp.substr(0, dash).c_str(), nullptr, 10);
    return true;
}

bool ProcessRuns(unsigned long pid) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return GetLastError() == ERROR_ACCESS_DENIED;  // it exists, it is just not ours to open
    DWORD code = 0;
    const bool running = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
    CloseHandle(process);
    return running;
}

bool Fail(Failure& failure, const char* code, const std::string& message) {
    failure.code = code;
    failure.message = message;
    return false;
}

// While it lives, the loader reports failures on this thread (a missing import, a damaged image)
// as errors instead of a modal system box.
class QuietLoaderErrors {
public:
    QuietLoaderErrors() { set_ = SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &previous_); }
    ~QuietLoaderErrors() {
        if (set_) SetThreadErrorMode(previous_, nullptr);
    }
    QuietLoaderErrors(const QuietLoaderErrors&) = delete;
    QuietLoaderErrors& operator=(const QuietLoaderErrors&) = delete;

private:
    DWORD previous_ = 0;
    BOOL set_ = FALSE;
};

}  // namespace

const char* OriginName(Origin origin) {
    switch (origin) {
        case Origin::Environment: return "FLOWSTATE_CORE_DLL";
        case Origin::PathFile: return "flowstate_core.path";
        case Origin::Default:
        default: return "bundle";
    }
}

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(length > 0 ? length : 0), '\0');
    if (length > 0)
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr,
                            nullptr);
    return out;
}

std::wstring FromUtf8(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(length > 0 ? length : 0), L'\0');
    if (length > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
    return out;
}

std::wstring ModuleDirectory(const void* address) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module))
        return {};
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) return {};
        if (length < path.size()) {
            path.resize(length);
            break;
        }
        path.resize(path.size() * 2);
    }
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

Source ResolveSource(const std::wstring& gupDirectory) {
    Source source;
    if (const std::wstring path = Trim(Environment(L"FLOWSTATE_CORE_DLL")); !path.empty()) {
        source = {Join(gupDirectory, path), Origin::Environment};
    } else if (const std::wstring line = FirstLine(ReadText(Join(gupDirectory, L"flowstate_core.path"))); !line.empty()) {
        source = {Join(gupDirectory, line), Origin::PathFile};
    } else {
        source = {Join(gupDirectory, L"core\\flowstate_core.dll"), Origin::Default};
    }
    source.path = FullPath(source.path);
    return source;
}

std::wstring ShadowDirectory() {
    wchar_t buffer[MAX_PATH + 1] = {};
    const DWORD length = GetTempPathW(MAX_PATH + 1, buffer);
    const std::wstring temp = length && length <= MAX_PATH ? std::wstring(buffer, length) : std::wstring(L".\\");
    return Join(temp, L"flowstate\\core");
}

std::string FormatFileTime(const FILETIME& time) {
    if (time.dwHighDateTime == 0 && time.dwLowDateTime == 0) return {};
    FILETIME local{};
    SYSTEMTIME st{};
    if (!FileTimeToLocalFileTime(&time, &local) || !FileTimeToSystemTime(&local, &st)) return {};
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour,
                  st.wMinute, st.wSecond);
    return buf;
}

bool SourceTime(const std::wstring& path, FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes)) return false;
    out = attributes.ftLastWriteTime;
    return true;
}

bool SourceSettled(const std::wstring& path) {
    // The linker keeps the output open for writing until it is complete.
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    const bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0;
    CloseHandle(file);
    return ok;
}

std::string Mismatch(const FsCoreApi& api, const Expectation& expected) {
    if (api.version == expected.coreApi && api.hostApiVersion == expected.hostApi &&
        api.maxSdkVersion == expected.maxSdk && api.msvcVersion == expected.msvc &&
        api.iteratorDebugLevel == expected.iteratorDebugLevel)
        return {};
    const auto value = [](const char* name, int core, int shell) {
        std::string s = std::string(name) + " " + std::to_string(core) + " (shell " + std::to_string(shell) + ")";
        return core == shell ? s : s + " MISMATCH";
    };
    return "the flowstate core does not match this FlowState.gup: " + value("core API", api.version, expected.coreApi) +
           ", " + value("host API", api.hostApiVersion, expected.hostApi) + ", " +
           value("3ds Max SDK", api.maxSdkVersion, expected.maxSdk) + ", " +
           value("MSVC", api.msvcVersion, expected.msvc) + ", " +
           value("iterator debug level", api.iteratorDebugLevel, expected.iteratorDebugLevel) +
           ". Rebuild both with the same toolchain, or deploy the new FlowState.gup and restart 3ds Max";
}

bool TableComplete(const FsCoreApi& a) {
    return a.initialize && a.shutdown && a.describe && a.paintRow;
}

void SweepShadows(const std::wstring& directory, const std::wstring& keep) {
    const std::wstring keepPdb = keep.empty() ? std::wstring() : WithExtension(keep, L".pdb");
    const unsigned long self = GetCurrentProcessId();
    std::vector<std::wstring> libraries, symbols;
    WIN32_FIND_DATAW entry{};
    HANDLE find = FindFirstFileW(Join(directory, std::wstring(kShadowPrefix) + L"*").c_str(), &entry);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring name = entry.cFileName;
        unsigned long owner = 0;
        if (!IsShadowName(name, owner)) continue;
        // Another running 3ds Max owns its copies: it may have just made one and not mapped it
        // yet. Only this process's old copies, and those of processes that are gone, are swept.
        if (owner != self && ProcessRuns(owner)) continue;
        const std::wstring path = Join(directory, name);
        if (_wcsicmp(path.c_str(), keep.c_str()) == 0 || _wcsicmp(path.c_str(), keepPdb.c_str()) == 0) continue;
        const bool library = _wcsicmp(name.substr(name.size() - 4).c_str(), L".dll") == 0;
        (library ? libraries : symbols).push_back(path);
    } while (FindNextFileW(find, &entry));
    FindClose(find);
    // A copy another 3ds Max still maps refuses deletion; keep its symbols then.
    for (const auto& path : libraries) DeleteFileW(path.c_str());
    for (const auto& path : symbols)
        if (!Exists(WithExtension(path, L".dll"))) DeleteFileW(path.c_str());
}

bool Load(const std::wstring& source, const std::wstring& directory, const Expectation& expected, Module& out,
          Failure& failure) {
    out = Module{};
    const std::string sourceText = ToUtf8(source);
    if (!Exists(source)) return Fail(failure, "CORE_LOAD_FAILED", "the flowstate core was not found at " + sourceText);

    std::error_code created;
    std::filesystem::create_directories(std::filesystem::path(directory), created);

    // A fresh name per load: the previous copy stays mapped until the swap.
    Module module;
    module.source = source;
    SourceTime(source, module.sourceTime);
    const unsigned long pid = GetCurrentProcessId();
    const unsigned long long tick = GetTickCount64();
    DWORD copyError = ERROR_FILE_EXISTS;
    for (unsigned attempt = 0; attempt < 64 && copyError == ERROR_FILE_EXISTS; ++attempt) {
        const std::wstring candidate = Join(directory, ShadowName(pid, tick + attempt, L".dll"));
        if (CopyFileW(source.c_str(), candidate.c_str(), TRUE)) {
            SetFileAttributesW(candidate.c_str(), FILE_ATTRIBUTE_NORMAL);  // a read-only copy could never be deleted
            module.shadow = candidate;
            copyError = ERROR_SUCCESS;
        } else {
            copyError = GetLastError();
        }
    }
    if (module.shadow.empty())
        return Fail(failure, "CORE_LOAD_FAILED",
                    "could not copy " + sourceText + " into " + ToUtf8(directory) + ": " + ErrorText(copyError));

    // Symbols for debugging the copy after the original's .pdb is rebuilt.
    const std::wstring sourcePdb = WithExtension(source, L".pdb");
    if (Exists(sourcePdb)) {
        const std::wstring shadowPdb = WithExtension(module.shadow, L".pdb");
        if (CopyFileW(sourcePdb.c_str(), shadowPdb.c_str(), FALSE)) {
            SetFileAttributesW(shadowPdb.c_str(), FILE_ATTRIBUTE_NORMAL);
            module.shadowPdb = shadowPdb;
        }
    }

    const auto discard = [&](const char* code, const std::string& message) {
        Unload(module);
        return Fail(failure, code, message);
    };

    // Mapping runs the core's static initializers; the entry returns its table.
    DWORD loadError = ERROR_SUCCESS;
    FsCoreApiFn entry = nullptr;
    {
        QuietLoaderErrors quiet;
        module.handle = LoadLibraryW(module.shadow.c_str());
        if (!module.handle) loadError = GetLastError();
        if (module.handle)
            entry = reinterpret_cast<FsCoreApiFn>(GetProcAddress(module.handle, FLOWSTATE_CORE_API_EXPORT));
        if (entry) {
            try {
                module.api = entry();
            } catch (...) {
                module.api = nullptr;
            }
        }
    }
    if (!module.handle)
        return discard("CORE_LOAD_FAILED", "LoadLibrary failed for " + ToUtf8(module.shadow) + " (a copy of " +
                                               sourceText + "): " + ErrorText(loadError));
    if (!entry)
        return discard("CORE_LOAD_FAILED",
                       sourceText + " does not export " FLOWSTATE_CORE_API_EXPORT "; it is not a flowstate core build");
    if (!module.api) return discard("CORE_LOAD_FAILED", sourceText + ": " FLOWSTATE_CORE_API_EXPORT " returned no table");
    if (const std::string mismatch = Mismatch(*module.api, expected); !mismatch.empty())
        return discard("CORE_VERSION_MISMATCH", mismatch + " (" + sourceText + ")");
    if (!TableComplete(*module.api))
        return discard("CORE_LOAD_FAILED", sourceText + ": the core's entry points are incomplete");

    out = std::move(module);
    module.handle = nullptr;  // owned by `out` now
    return true;
}

void Unload(Module& module) {
    if (module.handle) FreeLibrary(module.handle);
    if (!module.shadow.empty()) DeleteFileW(module.shadow.c_str());
    if (!module.shadowPdb.empty()) DeleteFileW(module.shadowPdb.c_str());
    module = Module{};
}

}  // namespace fsshell::loader
