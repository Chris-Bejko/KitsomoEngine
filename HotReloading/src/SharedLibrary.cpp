#include "SharedLibrary.h"

#ifdef _WIN32
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

namespace SharedLibrary
{
#ifdef _WIN32
    namespace
    {
        std::string LastErrorMessage()
        {
            const DWORD code = GetLastError();
            char *buffer = nullptr;
            const DWORD length = FormatMessageA(
                FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                code, 0, reinterpret_cast<LPSTR>(&buffer), 0, nullptr);
            std::string message = length ? std::string(buffer, length) : std::string();
            LocalFree(buffer);
            while (!message.empty() && (message.back() == '\n' || message.back() == '\r' || message.back() == ' '))
                message.pop_back();
            return "error " + std::to_string(code) + (message.empty() ? "" : ": " + message);
        }
    }

    Handle Open(const std::filesystem::path &path, std::string &error)
    {
        HMODULE module = LoadLibraryW(path.wstring().c_str());
        if (module == nullptr)
            error = LastErrorMessage();
        return module;
    }

    void *Symbol(Handle library, const char *name, std::string &error)
    {
        FARPROC symbol = GetProcAddress(static_cast<HMODULE>(library), name);
        if (symbol == nullptr)
            error = LastErrorMessage();
        return reinterpret_cast<void *>(symbol);
    }

    void Close(Handle library)
    {
        if (library != nullptr)
            FreeLibrary(static_cast<HMODULE>(library));
    }
#else
    namespace
    {
        std::string LastErrorMessage()
        {
            const char *message = dlerror();
            return message ? message : "unknown error";
        }
    }

    Handle Open(const std::filesystem::path &path, std::string &error)
    {
        // RTLD_LOCAL: the module's symbols don't leak into later modules, so a
        // hot-reloaded module never binds to the previous one's functions.
        dlerror();
        Handle module = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (module == nullptr)
            error = LastErrorMessage();
        return module;
    }

    void *Symbol(Handle library, const char *name, std::string &error)
    {
        dlerror();
        void *symbol = dlsym(library, name);
        if (symbol == nullptr)
            error = LastErrorMessage();
        return symbol;
    }

    void Close(Handle library)
    {
        if (library != nullptr)
            dlclose(library);
    }
#endif

    std::string FileName(const std::string &name)
    {
#if defined(_WIN32)
        return name + ".dll";
#elif defined(__APPLE__)
        return "lib" + name + ".dylib";
#else
        return "lib" + name + ".so";
#endif
    }
}
