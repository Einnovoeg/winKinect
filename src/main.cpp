#include "gui/gui_app.h"
#include "portable_runtime.h"

#include <windows.h>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    InitializePortableRuntime();
    return RunGuiApp(0, nullptr);
}
