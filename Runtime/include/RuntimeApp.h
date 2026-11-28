#pragma once

#include <string>

// The exported game's program: the runtime counterpart of EditorApp.
//
// Opens the project, loads the startup scene and plays it until the window
// closes. It lives in Core, so the game links ECSEngineCore only, and the
// generated main() (Export/Generated/RuntimeMain.cpp) is just a Config plus
// RuntimeApp::Run(). Engine fixes reach exported games without regenerating it.
class RuntimeApp
{
public:
    struct Config
    {
        std::string windowTitle = "Game";
        std::string startupScene; // set by the exporter's generated main()

        // Where Assets/ and build/Debug/GameScripts.dll are. A relative path is
        // resolved against the executable's folder (see useExecutableFolder).
        std::string projectRoot = ".";

        // Make the executable's folder the working directory before loading,
        // so the game works no matter where it was launched from (a shortcut,
        // a terminal in another folder, ...).
        bool useExecutableFolder = true;

        // Sync to the monitor (smooth, no tearing); frameLimit is used when
        // vsync is off or the window is hidden. --no-vsync turns it off.
        bool vsync = true;
        unsigned frameLimit = 60;
        bool visible = true;

        // Quit after this many frames; 0 runs until the window closes.
        // For smoke tests (--frames N).
        int maxFrames = 0;
    };

    // Reads the game's command-line options into `config`:
    //   --frames N   quit after N frames
    //   --hidden     no visible window
    //   --no-vsync   pace frames with the frame limit instead of vsync
    static void ApplyCommandLine(Config &config, int argc, char **argv);

    // The whole program: Init, the frame loop, Shutdown.
    // Returns the process exit code: 0, or 1 if the game failed to start.
    static int Run(Config config, int argc = 0, char **argv = nullptr);

    // The pieces Run() is made of.
    bool Init(const Config &config);
    bool IsRunning() const;
    void Events();
    void Update();
    void Render();
    void Shutdown();

private:
    int framesLeft = 0; // only counted when Config::maxFrames > 0
    bool limitFrames = false;
};
