#include "RuntimeApp.h"

#ifdef _WIN32
#include <Windows.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <string>

#include "Engine.h"
#include "Logger.h"
#include "SystemManager.h"
#include "UI/UIEventSystem.h"

namespace
{
    std::filesystem::path ExecutableFolder()
    {
#ifdef _WIN32
        wchar_t buffer[MAX_PATH];
        const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        if (length == 0 || length == MAX_PATH)
            return {};
        return std::filesystem::path(buffer).parent_path();
#else
        std::error_code ec;
        const std::filesystem::path executable = std::filesystem::read_symlink("/proc/self/exe", ec);
        return ec ? std::filesystem::path() : executable.parent_path();
#endif
    }

    void ReportStartupFailure(const RuntimeApp::Config &config, const std::string &reason)
    {
        LOG_ERROR("Game failed to start: ", reason);
        // A player who double-clicked the exe would otherwise just see the
        // window vanish. (Elsewhere there is no standard message box; the
        // error is in the log and on the terminal.)
#ifdef _WIN32
        if (config.visible)
        {
            const std::string text = reason + "\n\nSee runtime.log next to the game for details.";
            MessageBoxA(nullptr, text.c_str(), config.windowTitle.c_str(), MB_OK | MB_ICONERROR);
        }
#else
        (void)config;
#endif
    }
}

void RuntimeApp::ApplyCommandLine(Config &config, int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc)
            config.maxFrames = std::atoi(argv[++i]);
        else if (arg == "--hidden")
            config.visible = false;
        else if (arg == "--no-vsync")
            config.vsync = false;
    }
}

int RuntimeApp::Run(Config config, int argc, char **argv)
{
    ApplyCommandLine(config, argc, argv);

    RuntimeApp app;
    const bool started = app.Init(config);

    while (started && app.IsRunning())
    {
        app.Events();
        app.Update();
        app.Render();
    }

    app.Shutdown();
    return started ? 0 : 1;
}

bool RuntimeApp::Init(const Config &config)
{
    if (config.useExecutableFolder)
    {
        const std::filesystem::path folder = ExecutableFolder();
        std::error_code ec;
        if (!folder.empty())
            std::filesystem::current_path(folder, ec);
    }

    // After changing folder, so the log lands next to the game.
    Logger::get().SetLogToFile(true, "runtime.log");
    LOG_INFO("Runtime starting: ", config.windowTitle, " (scene '", config.startupScene, "')");

    limitFrames = config.maxFrames > 0;
    framesLeft = config.maxFrames;

    Engine &engine = Engine::get();

    // The exported game is always playing; set before anything loads, so
    // Load() runs Awake on the startup scene and OpenProject() loads the
    // prebuilt scripts DLL instead of building one.
    engine.appMode = Engine::AppMode::Runtime;
    engine.playing = true;

    engine.InitCore(config.windowTitle, config.frameLimit, config.visible);
    // A hidden window has no display to sync to.
    if (config.visible && config.vsync)
        engine.SetVSync(true);

    if (!engine.OpenProject(config.projectRoot))
    {
        ReportStartupFailure(config, "Could not open the game's project files (" +
                                         std::filesystem::absolute(config.projectRoot).string() + ").");
        engine.Quit();
        return false;
    }

    if (config.startupScene.empty())
    {
        ReportStartupFailure(config, "No startup scene was set when the game was exported.");
        engine.Quit();
        return false;
    }

    if (!engine.Load(config.startupScene))
    {
        ReportStartupFailure(config, "Could not load the startup scene '" + config.startupScene + "'.");
        engine.Quit();
        return false;
    }

    // Don't count loading time as the first frame.
    engine.ResetFixedTimestep();
    engine.deltaClock.restart();

    LOG_INFO("Runtime started");
    return true;
}

bool RuntimeApp::IsRunning() const
{
    return Engine::get().IsRunning();
}

void RuntimeApp::Events()
{
    Engine::get().PollEvents();
}

void RuntimeApp::Update()
{
    Engine &engine = Engine::get();

    engine.TickClock();
    engine.StepGameplay(engine.GetDt());
    engine.ProcessDestroyQueue();
    SystemsManager::get().Update();
    UIEventSystem::get().Update();

    if (limitFrames && --framesLeft <= 0)
    {
        LOG_INFO("Runtime: frame limit reached, quitting");
        engine.Quit();
    }
}

void RuntimeApp::Render()
{
    Engine &engine = Engine::get();
    sf::RenderWindow &window = engine.GetWindow();

    window.clear();
    engine.DrawWorld();
    window.display();
}

void RuntimeApp::Shutdown()
{
    LOG_INFO("Runtime exiting");
    Engine::get().Shutdown();
}
