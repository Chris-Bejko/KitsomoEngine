#pragma once

#include <filesystem>
#include <string>

class ProjectExporter
{
public:
    struct Settings
    {
        std::string gameName = "Game";
        std::string executableName = "Game";
        // Scene name (in Assets/Scenes, without ".scene"). Required.
        std::string startupScene;

        std::filesystem::path outputDirectory;

        // "Release" (optimised; what you ship) or "Debug" (debuggable, uses
        // the editor's existing debug builds). Release builds the engine core
        // and the game's scripts in Release first, so the first Release export
        // takes a few minutes.
        std::string configuration = "Release";

        bool copyAssets = true;
        bool copyOpenAL = true;
    };

    static bool Export(
        const std::filesystem::path& projectRoot,
        const Settings& settings);

private:
    static bool GenerateRuntimeFiles(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    static bool WriteRuntimeMain(
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    static bool WriteRuntimeCMake(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    static bool CopyProjectAssets(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& exportRoot);

    static bool CopyRuntimeDependencies(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    static bool CopyGameScripts(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    // Builds what a non-Debug export links: the engine core and the
    // project's scripts in settings.configuration.
    static bool BuildForConfiguration(
        const std::filesystem::path& projectRoot,
        const Settings& settings);

    static bool BuildExport(
        const std::filesystem::path& exportRoot,
        const Settings& settings);

    // After a successful build: delete what only the build needed
    // (Build/, Generated/, CMakeLists.txt), so the folder is just the game.
    static void RemoveBuildFiles(
        const std::filesystem::path& exportRoot);

    static bool CopyFileIfExists(
        const std::filesystem::path& source,
        const std::filesystem::path& destination);

    static bool RunCommand(
        const std::string& command,
        const std::filesystem::path& workingDirectory);

    static std::string EscapeCMake(
        const std::string& value);
};