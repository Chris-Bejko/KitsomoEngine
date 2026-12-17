#pragma once

#include "Dialog.h"
#include <string>

class ExportDialog : public Dialog
{
public:
    ExportDialog();

    void Draw() override;
    void Open() override;
    void Close() override;

private:
    bool showDialog = false;

    std::string gameName = "MyGame";
    std::string executableName = "MyGame";
    // Filled in on Open(): <project>/Export. (Used to be "Build", which on
    // Windows is the engine's own build folder; exporting wiped it.)
    std::string outputDirectory;
    // Chosen from the project's scenes; defaults to the open scene (Open()).
    std::string startupScene;

    char gameNameBuffer[256]{};
    char executableNameBuffer[256]{};
    char outputDirectoryBuffer[512]{};
    char startupSceneBuffer[256]{};
    
    bool copyAssets = true;
    bool releaseBuild = true; // Release (ship) vs Debug (debuggable)
    bool copyOpenAL = true;

    bool exporting = false;
};