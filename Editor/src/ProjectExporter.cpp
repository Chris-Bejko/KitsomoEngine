#include "ProjectExporter.h"

#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>

#include "Logger.h"
#include "ExportSafety.h"
#include "ScriptCompiler.h"
#include "ProjectModuleLoader.h"
#include "Engine.h"
#include "Platform.h"
#include "SharedLibrary.h"

namespace
{
    bool IsDebug(const ProjectExporter::Settings &settings) { return settings.configuration == "Debug"; }

    // "-d" for debug SFML, "" for release.
    std::string SfmlSuffix(const ProjectExporter::Settings &settings) { return IsDebug(settings) ? "-d" : ""; }

    std::filesystem::path EngineRootOf(const std::filesystem::path &projectRoot)
    {
        return std::filesystem::absolute(projectRoot.parent_path().parent_path());
    }

    // GameScripts.dll / libGameScripts.so
    std::string GameScriptsFileName() { return SharedLibrary::FileName("GameScripts"); }
}

bool ProjectExporter::Export(
    const std::filesystem::path &projectRoot,
    const Settings &settings)
{
    try
    {
        const std::filesystem::path absoluteProjectRoot =
            std::filesystem::absolute(projectRoot);

        if (!std::filesystem::exists(absoluteProjectRoot))
        {
            LOG_ERROR(
                "Project root does not exist: ",
                absoluteProjectRoot.string().c_str());

            return false;
        }

        if (settings.outputDirectory.empty())
        {
            LOG_ERROR("Export output directory is empty");
            return false;
        }

        const std::filesystem::path exportRoot =
            std::filesystem::absolute(
                settings.outputDirectory);

        LOG_INFO(
            "============================================");

        LOG_INFO(
            "Exporting project: ",
            settings.gameName.c_str());

        LOG_INFO(
            "Output: ",
            exportRoot.string().c_str());

        LOG_INFO(
            "============================================");

        // --------------------------------------------------------
        // Clean old export
        // --------------------------------------------------------

        // The folder is deleted and recreated below, so make sure it is a
        // safe place first (see ExportSafety.h).
        std::string unsafeReason;
        if (!ExportSafety::CheckLocation(exportRoot, std::filesystem::current_path(), absoluteProjectRoot, unsafeReason) ||
            !ExportSafety::CanClear(exportRoot, unsafeReason))
        {
            LOG_ERROR("Refusing to export to ", exportRoot.string().c_str(), ": ", unsafeReason);
            return false;
        }

        std::error_code ec;

        if (std::filesystem::exists(exportRoot))
        {
            std::filesystem::remove_all(
                exportRoot,
                ec);

            if (ec)
            {
                LOG_ERROR(
                    "Failed to clean export directory: ",
                    exportRoot.string().c_str(), " (", ec.message(), ")");

                return false;
            }
        }

        std::filesystem::create_directories(
            exportRoot);
        ExportSafety::WriteMarker(exportRoot);

        // --------------------------------------------------------
        // IMPORTANT:
        //
        // Make sure the GameScripts library exists before exporting.
        //
        // We use the existing project build.
        // --------------------------------------------------------

        {
            const std::filesystem::path scene =
                absoluteProjectRoot / "Assets" / "Scenes" / (settings.startupScene + ".scene");
            if (settings.startupScene.empty() || !std::filesystem::exists(scene))
            {
                LOG_ERROR("Export needs a startup scene that exists in Assets/Scenes (got '",
                          settings.startupScene, "')");
                return false;
            }
        }

        if (settings.configuration != "Debug" && settings.configuration != "Release")
        {
            LOG_ERROR("Unknown export configuration '", settings.configuration, "' (use Debug or Release)");
            return false;
        }

        // Debug uses the editor's own builds; Release builds its own.
        if (!IsDebug(settings) && !BuildForConfiguration(absoluteProjectRoot, settings))
            return false;

        const std::filesystem::path gameScripts =
            absoluteProjectRoot /
            "build" /
            settings.configuration /
            GameScriptsFileName();

        if (!std::filesystem::exists(gameScripts))
        {
            LOG_ERROR(
                GameScriptsFileName(), " was not found. "
                "Build the project before exporting: ",
                gameScripts.string().c_str());

            return false;
        }

        // --------------------------------------------------------
        // Generate runtime project
        // --------------------------------------------------------

        if (!GenerateRuntimeFiles(
                absoluteProjectRoot,
                exportRoot,
                settings))
        {
            return false;
        }

        // --------------------------------------------------------
        // Copy game DLL
        // --------------------------------------------------------

        if (!CopyGameScripts(
                absoluteProjectRoot,
                exportRoot,
                settings))
        {
            return false;
        }

        // --------------------------------------------------------
        // Copy assets
        // --------------------------------------------------------

        if (settings.copyAssets)
        {
            // project
            if (!CopyProjectAssets(
                    absoluteProjectRoot,
                    exportRoot))
            {
                return false;
            }
            const std::filesystem::path engineRoot = std::filesystem::current_path();

            // engine
            if (!CopyProjectAssets(
                    engineRoot,
                    exportRoot))
            {
                return false;
            }
        }

        // --------------------------------------------------------
        // Copy engine/runtime dependencies
        // --------------------------------------------------------

        if (!CopyRuntimeDependencies(absoluteProjectRoot, exportRoot, settings))
        {
            return false;
        }

        // --------------------------------------------------------
        // Build executable
        // --------------------------------------------------------

        if (!BuildExport(exportRoot, settings))
        {
            // Build files are kept on failure, for diagnosing it.
            return false;
        }

#ifdef _WIN32
        if (!IsDebug(settings))
        {
            for (const char *dll : {"msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"})
            {
                if (!std::filesystem::exists(exportRoot / dll))
                    LOG_WARNING("Export has no ", dll,
                                ": players without the Visual C++ Redistributable won't be able to start the game.");
            }
        }
#endif

        RemoveBuildFiles(exportRoot);

        LOG_INFO("============================================");

        LOG_INFO("EXPORT SUCCESSFUL");

        LOG_INFO("Executable: ", (exportRoot / Platform::ExecutableFileName(settings.executableName)).string().c_str());

        LOG_INFO("============================================");

        return true;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Export exception: ", e.what());

        return false;
    }
}

bool ProjectExporter::GenerateRuntimeFiles(
    const std::filesystem::path &projectRoot,
    const std::filesystem::path &exportRoot,
    const Settings &settings)
{
    const std::filesystem::path generated = exportRoot / "Generated";

    std::error_code ec;

    std::filesystem::create_directories(generated, ec);

    if (ec)
    {
        LOG_ERROR("Failed to create Generated directory");

        return false;
    }

    if (!WriteRuntimeMain(exportRoot, settings))
    {
        return false;
    }

    if (!WriteRuntimeCMake(projectRoot, exportRoot, settings))
    {
        return false;
    }

    return true;
}

// `value` as a C++ string literal (quotes and backslashes escaped).
static std::string CppString(const std::string &value)
{
    std::string out = "\"";
    for (char c : value)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}

bool ProjectExporter::WriteRuntimeMain(
    const std::filesystem::path &exportRoot,
    const Settings &settings)
{
    const std::filesystem::path mainFile =
        exportRoot / "Generated" / "RuntimeMain.cpp";

    std::ofstream file(mainFile);

    if (!file)
    {
        LOG_ERROR(
            "Failed to create runtime main.cpp");

        return false;
    }

    // All the game's logic lives in the engine (RuntimeApp); this file only
    // says which game it is. Command-line options (--frames, --hidden) are
    // handled by RuntimeApp::Run.
    file << "// Generated by the KitsomoEngine exporter. Do not edit.\n"
         << "#include \"RuntimeApp.h\"\n"
         << "\n"
         << "int main(int argc, char **argv)\n"
         << "{\n"
         << "    RuntimeApp::Config config;\n"
         << "    config.windowTitle = " << CppString(settings.gameName) << ";\n"
         << "    config.startupScene = " << CppString(settings.startupScene) << ";\n"
         << "    return RuntimeApp::Run(config, argc, argv);\n"
         << "}\n";

    return true;
}

bool ProjectExporter::WriteRuntimeCMake(
    const std::filesystem::path &projectRoot,
    const std::filesystem::path &exportRoot,
    const Settings &settings)
{
    const std::filesystem::path cmakeFile = exportRoot / "CMakeLists.txt";

    std::ofstream file(cmakeFile);

    if (!file)
    {
        LOG_ERROR("Failed to create runtime CMakeLists.txt");

        return false;
    }

    // CMake target names can't contain spaces ("project(Color Bullets)" makes
    // CMake look for a language called "Bullets"), so the target gets a safe
    // identifier and OUTPUT_NAME keeps the real executable name.
    std::string target;
    for (char c : settings.executableName)
        target += (std::isalnum(static_cast<unsigned char>(c)) || c == '_') ? c : '_';
    if (target.empty() || std::isdigit(static_cast<unsigned char>(target[0])))
        target = "Game_" + target;

    const std::string engineRoot = std::filesystem::absolute(projectRoot.parent_path().parent_path()).string();

    file << "cmake_minimum_required(VERSION 3.20)\n";
    file << "project("
         << target
         << ")\n\n";

    file << "set(CMAKE_CXX_STANDARD 17)\n";
    file << "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n";
    file << "set(CMAKE_CXX_EXTENSIONS OFF)\n\n";

    file << "set(ENGINE_ROOT \""
         << EscapeCMake(engineRoot)
         << "\")\n";

    file << "set(EXPORT_ROOT \""
         << EscapeCMake(exportRoot.string())
         << "\")\n\n";

    file << "if(WIN32)\n";
    file << "    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)\n";
    file << "endif()\n\n";

    // ------------------------------------------------------------
    // Runtime executable
    // ------------------------------------------------------------

    file << "add_executable("
         << target
         << "\n";

    file << "    \"${EXPORT_ROOT}/Generated/RuntimeMain.cpp\"\n";

    file << ")\n\n";

    // ------------------------------------------------------------
    // Includes
    // ------------------------------------------------------------

    file << "target_include_directories("
         << target
         << " PRIVATE\n";

    file << "    \"${ENGINE_ROOT}\"\n";
    file << "    \"${ENGINE_ROOT}/Base/include\"\n";
    file << "    \"${ENGINE_ROOT}/Managers/include\"\n";
    file << "    \"${ENGINE_ROOT}/Systems/include\"\n";
    file << "    \"${ENGINE_ROOT}/DataClasses/include\"\n";
    file << "    \"${ENGINE_ROOT}/Tools/include\"\n";
    file << "    \"${ENGINE_ROOT}/Collision\"\n";
    file << "    \"${ENGINE_ROOT}/Components\"\n";
    file << "    \"${ENGINE_ROOT}/UI\"\n";
    // Field types and the scene format (Engine.h -> SerializableScript.h).
    file << "    \"${ENGINE_ROOT}/Serialization/include\"\n";
    file << "    \"${ENGINE_ROOT}/HotReloading/include\"\n";
    file << "    \"${ENGINE_ROOT}/Runtime/include\"\n";
    file << "    \"${ENGINE_ROOT}/include\"\n";

    file << ")\n\n";

    // ------------------------------------------------------------
    // Engine library
    // ------------------------------------------------------------

    file << "target_link_directories("
         << target
         << " PRIVATE\n";

    file << "    \"${ENGINE_ROOT}/build/" << settings.configuration << "\"\n";
    file << "    \"${ENGINE_ROOT}/lib\"\n";

    file << ")\n\n";

    // ------------------------------------------------------------
    // SFML
    // ------------------------------------------------------------

    // Windows: the bundled MSVC SFML. Elsewhere the engine build puts the
    // SFML it builds in build/<Config>, which is already a link directory.
    file << "if(WIN32)\n";
    file << "    set(SFML_STATIC_LIBRARIES FALSE)\n";
    file << "    set(SFML_DIR "
            "\"${ENGINE_ROOT}/lib/cmake/SFML\")\n";
    file << "    find_package(SFML 2.6 "
            "COMPONENTS graphics window system audio REQUIRED)\n";
    file << "endif()\n\n";

    // ------------------------------------------------------------
    // Link
    // ------------------------------------------------------------

    file << "target_link_libraries("
         << target
         << " PRIVATE\n";

    file << "    ECSEngineCore\n";

    const std::string sfml = SfmlSuffix(settings);
    file << "    sfml-graphics" << sfml << "\n";
    file << "    sfml-window" << sfml << "\n";
    file << "    sfml-system" << sfml << "\n";
    file << "    sfml-audio" << sfml << "\n";

    file << ")\n\n";

    // SFML's own dependencies. The import libraries are in lib/ on Windows;
    // elsewhere the SFML libraries already link theirs.
    file << "if(WIN32)\n";
    file << "    target_link_libraries(" << target << " PRIVATE\n";
    file << "        opengl32 winmm gdi32 freetype flac vorbis vorbisenc vorbisfile ogg openal32\n";
    file << "    )\n";
    file << "endif()\n\n";

    // ------------------------------------------------------------
    // Put executable directly in export root
    // ------------------------------------------------------------

    file << "set_target_properties("
         << target
         << " PROPERTIES\n";

    file << "    OUTPUT_NAME \""
         << EscapeCMake(settings.executableName)
         << "\"\n";

    file << "    RUNTIME_OUTPUT_DIRECTORY_DEBUG "
            "\"${EXPORT_ROOT}\"\n";

    file << "    RUNTIME_OUTPUT_DIRECTORY_RELEASE "
            "\"${EXPORT_ROOT}\"\n";

    file << ")\n";

    // Linux: find the engine, scripts and SFML libraries next to the
    // executable wherever the game is moved, not in this machine's build tree.
    file << "if(NOT WIN32)\n";
    file << "    set_target_properties(" << target << " PROPERTIES BUILD_RPATH \"$ORIGIN\")\n";
    file << "endif()\n";

    // ------------------------------------------------------------
    // Visual C++ runtime (Release only)
    //
    // The game, the engine DLL, the scripts and SFML all need
    // MSVCP140.dll / VCRUNTIME140.dll. Many PCs have them, a fresh Windows
    // install does not, so ship them next to the exe ("app-local"; allowed
    // by the VC++ redistributable licence). CMake finds them in the Visual
    // Studio install. The debug runtime may not be redistributed, and a
    // Debug export only makes sense on a machine with Visual Studio.
    // ------------------------------------------------------------

    if (!IsDebug(settings))
    {
        file << "\nif(MSVC)\n";
        file << "    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)\n";
        file << "    include(InstallRequiredSystemLibraries)\n";
        file << "    if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)\n";
        file << "        add_custom_command(TARGET " << target << " POST_BUILD\n";
        file << "            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} \"${EXPORT_ROOT}\"\n";
        file << "        )\n";
        file << "    else()\n";
        file << "        message(WARNING \"Visual C++ runtime DLLs not found; the game will need the VC++ Redistributable installed.\")\n";
        file << "    endif()\n";
        file << "endif()\n";
    }

    return true;
}

void ProjectExporter::RemoveBuildFiles(const std::filesystem::path &exportRoot)
{
    // The marker file (ExportSafety) stays: it is what allows the next export
    // to replace this folder.
    for (const char *name : {"Build", "Generated", "CMakeLists.txt"})
    {
        std::error_code ec;
        std::filesystem::remove_all(exportRoot / name, ec);
        if (ec)
            LOG_WARNING("Could not remove build files '", name, "' from the export: ", ec.message());
    }
}

bool ProjectExporter::BuildForConfiguration(const std::filesystem::path &projectRoot, const Settings &settings)
{
    // The engine core. Safe while the editor runs: the editor has only the
    // Debug DLL loaded.
    const std::filesystem::path engineRoot = EngineRootOf(projectRoot);
    LOG_INFO("Building engine core (", settings.configuration, ")...");
    if (!RunCommand("cmake --build \"" + (engineRoot / "build").string() + "\" --config " + settings.configuration +
                        " --target ECSEngineCore",
                    engineRoot))
    {
        LOG_ERROR("Building the engine core in ", settings.configuration,
                  " failed. Is the engine configured? (cmake --preset all, or --preset linux)");
        return false;
    }

    // The project's scripts, against that core. (The editor's Debug
    // build and its hot-reload copy are not touched.)
    LOG_INFO("Building game scripts (", settings.configuration, ")...");
    if (!ScriptCompiler::GenerateAndCompile(projectRoot.string(), settings.configuration))
    {
        LOG_ERROR("Building the game scripts in ", settings.configuration, " failed: ", ScriptCompiler::lastError);
        return false;
    }
    return true;
}

bool ProjectExporter::CopyGameScripts(const std::filesystem::path &projectRoot, const std::filesystem::path &exportRoot, const Settings &settings)
{
    const std::filesystem::path source =
        projectRoot /
        "build" /
        settings.configuration /
        GameScriptsFileName();

    // Next to the executable (where RuntimeApp's loader looks first).
    const std::filesystem::path destination =
        exportRoot /
        GameScriptsFileName();

    std::error_code ec;

    std::filesystem::create_directories(destination.parent_path(), ec);

    if (ec)
    {
        LOG_ERROR("Failed to create runtime DLL directory");

        return false;
    }

    return CopyFileIfExists(source, destination);
}

bool ProjectExporter::CopyProjectAssets(const std::filesystem::path &sourceRoot, const std::filesystem::path &exportRoot)
{
    const std::filesystem::path source = sourceRoot / "Assets";

    const std::filesystem::path destination = exportRoot / "Assets";

    if (!std::filesystem::exists(source))
    {
        LOG_ERROR("Project Assets directory does not exist: ", source.string().c_str());

        return false;
    }

    LOG_INFO("Copying project assets...");

    std::error_code ec;

    std::filesystem::copy(source, destination, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);

    if (ec)
    {
        LOG_ERROR("Failed to copy project assets: ", ec.message().c_str());

        return false;
    }

    return true;
}

bool ProjectExporter::CopyRuntimeDependencies(const std::filesystem::path &projectRoot, const std::filesystem::path &exportRoot, const Settings &settings)
{
    const std::filesystem::path engineRoot = std::filesystem::absolute(projectRoot.parent_path().parent_path());

    [[maybe_unused]] const std::filesystem::path binRoot = engineRoot / "bin"; // Windows: SFML and OpenAL DLLs
    const std::filesystem::path engineBuild = engineRoot / "build" / settings.configuration;

    // ------------------------------------------------------------
    // Engine core (ECSEngineCore.dll / libECSEngineCore.so)
    // ------------------------------------------------------------

    const std::string engineLibrary = SharedLibrary::FileName("ECSEngineCore");

    if (!CopyFileIfExists(engineBuild / engineLibrary, exportRoot / engineLibrary))
    {
        LOG_ERROR("Failed to copy ", engineLibrary);
        return false;
    }

    // ------------------------------------------------------------
    // SFML
    // ------------------------------------------------------------

    const std::string sfml = SfmlSuffix(settings);

#ifdef _WIN32
    const std::filesystem::path sfmlFolder = binRoot;
    const std::string sfmlPrefix = "sfml-", sfmlExtension = "-2.dll";
#else
    // The engine build puts the SFML it builds next to the engine library.
    // Copy the files under the names the libraries load each other by
    // (their soname, e.g. libsfml-graphics-d.so.2.6).
    const std::filesystem::path sfmlFolder = engineBuild;
    const std::string sfmlPrefix = "libsfml-", sfmlExtension = ".so.2.6";
#endif

    for (const char *module : {"graphics", "window", "system", "audio"})
    {
        const std::string library = sfmlPrefix + module + sfml + sfmlExtension;
        // copy_file follows symlinks, so this copies the library itself.
        if (!CopyFileIfExists(sfmlFolder / library, exportRoot / library))
        {
            LOG_ERROR("Failed to copy SFML library: ", library.c_str());

            return false;
        }
    }

    // ------------------------------------------------------------
    // OpenAL (on Linux, like SFML's other dependencies, it comes from the
    // player's system)
    // ------------------------------------------------------------

#ifdef _WIN32
    if (settings.copyOpenAL)
    {
        const std::filesystem::path openAL =
            binRoot / "OpenAL32.dll";

        if (std::filesystem::exists(openAL))
        {
            if (!CopyFileIfExists(openAL, exportRoot / "OpenAL32.dll"))
            {
                return false;
            }
        }
        else
        {
            LOG_WARNING(
                "OpenAL32.dll not found: ",
                openAL.string().c_str());
        }
    }
#endif

    return true;
}

bool ProjectExporter::CopyFileIfExists(
    const std::filesystem::path &source,
    const std::filesystem::path &destination)
{
    if (!std::filesystem::exists(source))
    {
        LOG_ERROR(
            "Required file does not exist: ",
            source.string().c_str());

        return false;
    }

    std::error_code ec;

    std::filesystem::create_directories(
        destination.parent_path(),
        ec);

    if (ec)
    {
        LOG_ERROR(
            "Failed to create destination directory: ",
            destination.parent_path().string().c_str());

        return false;
    }

    std::filesystem::copy_file(
        source,
        destination,
        std::filesystem::copy_options::overwrite_existing,
        ec);

    if (ec)
    {
        LOG_ERROR(
            "Failed to copy ",
            source.string().c_str(),
            " -> ",
            destination.string().c_str(),
            ": ",
            ec.message().c_str());

        return false;
    }

    LOG_INFO(
        "Copied: ",
        source.filename().string().c_str());

    return true;
}

bool ProjectExporter::BuildExport(
    const std::filesystem::path &exportRoot,
    const Settings &settings)
{
    const std::filesystem::path buildDirectory =
        exportRoot / "Build";

    std::error_code ec;

    std::filesystem::create_directories(
        buildDirectory,
        ec);

    if (ec)
    {
        LOG_ERROR(
            "Failed to create export build directory");

        return false;
    }

    // ------------------------------------------------------------
    // Configure
    // ------------------------------------------------------------

    std::string configureCommand =
        "cmake " + Platform::CMakeGeneratorArguments() +
        "-S \"" +
        exportRoot.string() +
        "\" "
        "-B \"" +
        buildDirectory.string() +
        "\"";

    LOG_INFO(
        "Configuring standalone runtime...");

    if (!RunCommand(
            configureCommand,
            exportRoot))
    {
        return false;
    }

    // ------------------------------------------------------------
    // Build
    // ------------------------------------------------------------

    std::string buildCommand =
        "cmake --build \"" +
        buildDirectory.string() +
        "\" "
        "--config " + settings.configuration;

    LOG_INFO(
        "Building standalone executable (", settings.configuration, ")...");

    if (!RunCommand(
            buildCommand,
            exportRoot))
    {
        return false;
    }

    // ------------------------------------------------------------
    // Verify executable
    // ------------------------------------------------------------

    const std::filesystem::path executable =
        exportRoot /
        Platform::ExecutableFileName(settings.executableName);

    if (!std::filesystem::exists(executable))
    {
        LOG_ERROR(
            "CMake completed but executable was not found: ",
            executable.string().c_str());

        return false;
    }

    return true;
}

std::string ProjectExporter::EscapeCMake(
    const std::string &value)
{
    std::string result;

    for (char c : value)
    {
        if (c == '\\')
        {
            result += '/';
        }
        else if (c == '"')
        {
            result += "\\\"";
        }
        else
        {
            result += c;
        }
    }

    return result;
}

bool ProjectExporter::RunCommand(
    const std::string &command,
    const std::filesystem::path &workingDirectory)
{
    LOG_INFO(
        "COMMAND: ",
        command.c_str());

    const std::string fullCommand =
        Platform::ChangeDirectoryCommand(workingDirectory) +
        command;

    const int result =
        std::system(fullCommand.c_str());

    if (result != 0)
    {
        LOG_ERROR(
            "Command failed with exit code: ",
            std::to_string(result).c_str());

        return false;
    }

    return true;
}