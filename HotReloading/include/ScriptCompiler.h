#pragma once

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <ctime>

#include "Logger.h"
#include "Platform.h"
#include "SharedLibrary.h"

class ScriptCompiler
{
public:
    inline static std::string lastError = "";
    inline static bool lastCompileFailed = false;
    inline static std::string enginePath = "";
    inline static int buildGeneration = 0;

    // Builds <project>/build/<configuration>/GameScripts.dll (libGameScripts.so
    // on Linux; "Debug" for the
    // editor; the exporter also builds "Release").
    static bool GenerateAndCompile(const std::string& projectPath, const std::string& configuration = "Debug")
    {
        const std::string resolvedEnginePath = GetEnginePath();

        const std::filesystem::path projectRoot =
            std::filesystem::absolute(projectPath);

        lastCompileFailed = false;
        lastError.clear();

        // ------------------------------------------------------------
        // New build generation
        // ------------------------------------------------------------

        ++buildGeneration;

        // ------------------------------------------------------------
        // Build log directory
        // ------------------------------------------------------------

        const std::filesystem::path logDirectory =
            projectRoot / "Generated" / "BuildLogs";

        std::error_code ec;

        std::filesystem::create_directories(
            logDirectory,
            ec);

        if (ec)
        {
            LOG_ERROR(
                "Failed to create build log directory: ",
                logDirectory.string().c_str());

            lastCompileFailed = true;
            lastError =
                "Failed to create build log directory";

            return false;
        }

        const std::string timestamp =
            GetTimestamp();

        const std::filesystem::path logFile =
            logDirectory /
            ("GameScripts_build_" +
             timestamp +
             "_gen_" +
             std::to_string(buildGeneration) +
             ".log");

        LOG_INFO(
            "GameScripts build log: ",
            logFile.string().c_str());

        // ------------------------------------------------------------
        // Helper for running commands
        // ------------------------------------------------------------

        auto RunCommand =
            [&](const std::string& command,
                const std::string& description) -> bool
        {
            LOG_INFO(description.c_str());

            AppendLog(
                logFile,
                "\n============================================================\n"
                + description +
                "\n============================================================\n"
                "COMMAND:\n" +
                command +
                "\n\nOUTPUT:\n");

            const std::string loggedCommand =
                command +
                " >> \"" +
                logFile.string() +
                "\" 2>&1";

            const int result =
                std::system(
                    loggedCommand.c_str());

            AppendLog(
                logFile,
                "\nEXIT CODE: " +
                std::to_string(result) +
                "\n");

            if (result != 0)
            {
                lastCompileFailed = true;

                lastError =
                    description +
                    " failed. See build log: " +
                    logFile.string();

                LOG_ERROR(
                    description.c_str(),
                    " FAILED. See: ",
                    logFile.string().c_str());

                return false;
            }

            return true;
        };

        // ------------------------------------------------------------
        // 1. Generate registry
        // ------------------------------------------------------------

        std::string genCmd =
            std::string(Platform::PythonCommand()) + " \"" +
            resolvedEnginePath +
            "/Tools/GenerateRegistry.py\" \"" +
            projectRoot.string() +
            "\" \"" +
            resolvedEnginePath +
            "\"";

        if (!RunCommand(
                genCmd,
                "Generating component registry..."))
        {
            return false;
        }

        // ------------------------------------------------------------
        // 2. Configure CMake
        // ------------------------------------------------------------

        std::string configureCmd =
            "cmake " + Platform::CMakeGeneratorArguments() +
            "-S \"" +
            (projectRoot / "Generated").string() +
            "\" "
            "-B \"" +
            (projectRoot / "build").string() +
            "\" "
            "-DENGINE_ROOT=\"" +
            resolvedEnginePath +
            "\" "
            "-DPROJECT_ROOT=\"" +
            projectRoot.string() +
            "\" "
            "-DBUILD_GENERATION=" +
            BuildTag();

        RemoveStalePdbs(projectRoot);

        if (!RunCommand(
                configureCmd,
                "Configuring script module..."))
        {
            return false;
        }

        // ------------------------------------------------------------
        // 3. Build GameScripts
        // ------------------------------------------------------------

        // Scripts compiled against an older engine build are not safe to load:
        // if a header changed a class layout (e.g. a virtual added/removed on
        // Component), stale objects and the new engine disagree about memory
        // and vtables. Incremental builds don't always catch that, so whenever
        // the engine DLL differs from the one the scripts were last built
        // against, rebuild them from clean.
        // One stamp per configuration: Debug and Release scripts link different
        // engine DLLs (build/Debug vs build/Release).
        const std::filesystem::path stampFile =
            projectRoot / "build" / (configuration == "Debug" ? std::string("engine_stamp.txt") : "engine_stamp_" + configuration + ".txt");
        const std::string engineStamp = EngineStamp(resolvedEnginePath, configuration);
        std::string previousStamp;
        {
            std::ifstream in(stampFile);
            std::getline(in, previousStamp);
        }
        const bool engineChanged = engineStamp.empty() || engineStamp != previousStamp;

        std::string buildCmd =
            "cmake --build \"" +
            (projectRoot / "build").string() +
            "\" "
            "--target GameScripts "
            "--config " + configuration;
        if (engineChanged)
            buildCmd += " --clean-first";

        if (!RunCommand(
                buildCmd,
                engineChanged ? "Compiling scripts (clean: engine changed since last build)..." : "Compiling scripts..."))
        {
            return false;
        }

        if (!engineStamp.empty())
            std::ofstream(stampFile) << engineStamp << "\n";

        // ------------------------------------------------------------
        // Success
        // ------------------------------------------------------------

        LOG_INFO(
            "Scripts compiled successfully!");

        AppendLog(
            logFile,
            "\n============================================================\n"
            "BUILD SUCCESSFUL\n"
            "============================================================\n");

        return true;
    }

private:
    // Names this build's debug symbols: GameScripts_<process>_<generation>.pdb.
    // The process id keeps two programs building the same project (the editor
    // and the project check) from fighting over one locked PDB ("C1041:
    // cannot open program database"); the generation keeps each hot reload's
    // PDB separate from the one the loaded DLL still uses.
    static std::string BuildTag()
    {
        return std::to_string(Platform::ProcessId()) + "_" + std::to_string(buildGeneration);
    }

    // Old PDBs from earlier runs pile up in build/PDB. Remove those of other
    // processes; ones still in use (locked) simply fail to delete and stay.
    static void RemoveStalePdbs(const std::filesystem::path &projectRoot)
    {
        const std::filesystem::path folder = projectRoot / "build" / "PDB";
        const std::string mine = "GameScripts_" + std::to_string(Platform::ProcessId()) + "_";
        std::error_code ec;
        for (const auto &entry : std::filesystem::directory_iterator(folder, ec))
        {
            const std::string name = entry.path().filename().string();
            if (name.rfind("GameScripts_", 0) == 0 && name.rfind(mine, 0) != 0)
            {
                std::error_code ignored;
                std::filesystem::remove(entry.path(), ignored);
            }
        }
    }


    // Identifies the engine build the scripts link against ("" if unknown).
    static std::string EngineStamp(const std::string &enginePath, const std::string &configuration)
    {
        std::error_code ec;
        const std::filesystem::path dll =
            std::filesystem::path(enginePath) / "build" / configuration / SharedLibrary::FileName("ECSEngineCore");
        const auto size = std::filesystem::file_size(dll, ec);
        if (ec)
            return "";
        const auto time = std::filesystem::last_write_time(dll, ec);
        if (ec)
            return "";
        return std::to_string(time.time_since_epoch().count()) + ":" + std::to_string(size);
    }

    static std::string GetEnginePath()
    {
        if (!enginePath.empty())
        {
            return enginePath;
        }

        enginePath =
            std::filesystem::current_path().string();

        return enginePath;
    }

    static std::string GetTimestamp()
    {
        const auto now =
            std::chrono::system_clock::now();

        const std::time_t time =
            std::chrono::system_clock::to_time_t(now);

        std::tm localTime{};

#ifdef _WIN32
        localtime_s(
            &localTime,
            &time);
#else
        localtime_r(
            &time,
            &localTime);
#endif

        std::ostringstream stream;

        stream << std::put_time(
            &localTime,
            "%Y%m%d_%H%M%S");

        return stream.str();
    }

    static void AppendLog(
        const std::filesystem::path& file,
        const std::string& text)
    {
        std::ofstream output(
            file,
            std::ios::app);

        if (!output)
        {
            return;
        }

        output << text;
        output.flush();
    }
};