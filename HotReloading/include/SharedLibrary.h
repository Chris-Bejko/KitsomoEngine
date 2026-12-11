#pragma once

#include <filesystem>
#include <string>

// Loads a shared library at runtime: LoadLibrary on Windows, dlopen elsewhere.
// Used for the project's GameScripts module.
namespace SharedLibrary
{
    using Handle = void *;

    // nullptr on failure; `error` then says why.
    Handle Open(const std::filesystem::path &path, std::string &error);

    // nullptr if the library does not export `name`; `error` then says why.
    void *Symbol(Handle library, const char *name, std::string &error);

    void Close(Handle library);

    // The file a CMake SHARED library target called `name` builds:
    // "GameScripts.dll" on Windows, "libGameScripts.so" on Linux,
    // "libGameScripts.dylib" on macOS.
    std::string FileName(const std::string &name);
}

// Marks a function a shared library exports for SharedLibrary::Symbol.
#ifdef _WIN32
#define KITSOMO_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#define KITSOMO_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif
