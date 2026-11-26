#pragma once
// Loads flowstate_core.dll from a shadow copy, so the build can overwrite the original while
// 3ds Max runs. Shell code; no 3ds Max SDK. The same loader as spectra's, bloom's and 3dsmax-mcp's.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "flowstate/abi.h"

namespace fsshell::loader {

// What this shell requires of a core.
struct Expectation {
    int coreApi;
    int hostApi;
    int maxSdk;
    int msvc;
    int iteratorDebugLevel;
};

enum class Origin { Environment, PathFile, Default };

struct Source {
    std::wstring path;
    Origin origin = Origin::Default;
};

struct Module {
    HMODULE handle = nullptr;
    const FsCoreApi* api = nullptr;
    std::wstring source;     // the DLL the build writes
    std::wstring shadow;     // the copy that is mapped
    std::wstring shadowPdb;
    FILETIME sourceTime{};
};

struct Failure {
    std::string code;
    std::string message;
};

const char* OriginName(Origin origin);
std::string ToUtf8(const std::wstring& text);
std::wstring FromUtf8(const std::string& text);

// Folder of the module that contains `address`.
std::wstring ModuleDirectory(const void* address);
// FLOWSTATE_CORE_DLL, else the first line of flowstate_core.path next to the .gup, else
// <gup folder>\core\flowstate_core.dll. Relative paths are relative to the .gup's folder.
Source ResolveSource(const std::wstring& gupDirectory);
std::wstring ShadowDirectory();  // %TEMP%\flowstate\core
std::string FormatFileTime(const FILETIME& time);
// The source's last write time; false when it cannot be read.
bool SourceTime(const std::wstring& path, FILETIME& out);
// True when nothing holds the file open for writing (the linker finished it).
bool SourceSettled(const std::wstring& path);

// Empty when the shell may bind `api`; otherwise why not.
std::string Mismatch(const FsCoreApi& api, const Expectation& expected);
bool TableComplete(const FsCoreApi& api);

// Deletes shadow copies left by earlier loads of this process (except `keep`) and by processes
// that no longer run. Copies of another running 3ds Max are left alone.
void SweepShadows(const std::wstring& directory, const std::wstring& keep);
// Copies `source` under a fresh name, maps it and checks its table. The core is not initialized.
bool Load(const std::wstring& source, const std::wstring& directory, const Expectation& expected, Module& out,
          Failure& failure);
// FreeLibrary and delete the copy.
void Unload(Module& module);

}  // namespace fsshell::loader
