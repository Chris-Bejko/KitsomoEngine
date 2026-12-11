#pragma once

#include <filesystem>
#include <string>

#ifdef _WIN32
#include <process.h> // _getpid
#else
#include <unistd.h> // getpid
#endif

// The few things the editor's build tools (script compiler, exporter, project
// check) do differently per platform.
namespace Platform
{
    // "Game.exe" on Windows, "Game" elsewhere.
    inline std::string ExecutableFileName(const std::string &name)
    {
#ifdef _WIN32
        return name + ".exe";
#else
        return name;
#endif
    }

    // Arguments for `cmake -S ... -B ...` that choose the generator. The
    // build tools expect a multi-config build folder (outputs in
    // build/<Config>/, `--config` picks the configuration): Visual Studio,
    // CMake's default on Windows, is one; elsewhere use Ninja Multi-Config.
    inline std::string CMakeGeneratorArguments()
    {
#ifdef _WIN32
        return "";
#else
        return "-G \"Ninja Multi-Config\" ";
#endif
    }

    // Python 3 is "python" on Windows; most Linux distros only have "python3".
    inline const char *PythonCommand()
    {
#ifdef _WIN32
        return "python";
#else
        return "python3";
#endif
    }

    inline int ProcessId()
    {
#ifdef _WIN32
        return _getpid();
#else
        return static_cast<int>(getpid());
#endif
    }

    // Prefix for a shell command so it runs in `folder`.
    inline std::string ChangeDirectoryCommand(const std::filesystem::path &folder)
    {
#ifdef _WIN32
        return "cd /d \"" + folder.string() + "\" && ";
#else
        return "cd \"" + folder.string() + "\" && ";
#endif
    }
}
