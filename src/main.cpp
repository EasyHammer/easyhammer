#include "EasyHammer/App.h"
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

static int RunEditor() {
    App app;
    if (!app.Init()) {
        fprintf(stderr, "Failed to initialize EasyHammer\n");
        return 1;
    }
    app.Run();
    return 0;
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return RunEditor();
}
#else
int main() {
    return RunEditor();
}
#endif
