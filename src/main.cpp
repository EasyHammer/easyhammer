#include "EasyHammer/App.h"
#include <cstdio>
#include <string>
#include "EasyHammer/MCPServer.h"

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
    if (std::string(GetCommandLineA()).find("--mcp") != std::string::npos) return RunMCPServer();
    return RunEditor();
}
#else
int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--mcp") return RunMCPServer();
    return RunEditor();
}
#endif
