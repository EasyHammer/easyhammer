#include "EasyHammer/App.h"

#include <stdio.h>

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hInstance; (void)hPrevInstance; (void)lpCmdLine; (void)nCmdShow;
    return main(0, nullptr);
}
#endif

int main(int argc, char** argv) {
    (void)argc; (void)argv;

    App app;
    if (!app.Init()) {
        fprintf(stderr, "Failed to initialize EasyHammer\n");
        return 1;
    }
    app.Run();
    app.Shutdown();
    return 0;
}
