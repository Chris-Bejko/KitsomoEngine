#include "EditorApp.h"
#include "Logger.h"

// The editor. (The exported game has its own main: Export/Generated/RuntimeMain.cpp.)
int main()
{
    EditorApp &editor = EditorApp::get();
    editor.Init();

    while (editor.IsRunning())
    {
        editor.Events();
        editor.Update();
        editor.Render();
    }

    LOG_INFO("EXITING");
    editor.Shutdown();

    return 0;
}
