#include "EditorApp.h"
#include "Logger.h"

// The editor. (The exported game runs RuntimeApp instead; see Runtime/RuntimeApp.h.)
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
