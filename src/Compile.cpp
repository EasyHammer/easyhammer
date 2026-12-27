#include "EasyHammer/Compile.h"

#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <fstream>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

MapCompiler::MapCompiler() {}

MapCompiler::~MapCompiler() {}

std::vector<CompilePreset> MapCompiler::GetPresets() {
    return {
        {"Fast",  "-fast", "-fast", "-fast"},
        {"Full",  "",      "",      ""},
        {"HDR",   "-hdr",  "",      "-hdr"},
    };
}

bool MapCompiler::DetectLeaks(const std::string& log) {
    // Leak indicators in vbsp/vrad output
    const char* leakSignatures[] = {
        "**** leaked ****",
        "**** LEAKED ****",
        " leaked!",
    };
    for (const char* sig : leakSignatures) {
        if (log.find(sig) != std::string::npos) return true;
    }
    return false;
}

CompileResult MapCompiler::RunTool(
    const std::filesystem::path& toolPath,
    const std::string& args,
    const std::filesystem::path& workingDir) {

    CompileResult result;
    std::error_code pathError;
    if (!std::filesystem::exists(toolPath, pathError) || pathError) {
        result.exitCode = -1;
        result.stderrLog = "Compile tool not found: " + toolPath.string();
        return result;
    }

#ifdef _WIN32
    // Merge stdout and stderr into one pipe. Reading two pipes serially can
    // deadlock if the child fills the pipe that the parent is not reading.
    std::string cmdLine = "\"" + toolPath.string() + "\" " + args;

    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    HANDLE hOutputRead = nullptr, hOutputWrite = nullptr;
    if (!CreatePipe(&hOutputRead, &hOutputWrite, &sa, 0)) {
        result.exitCode = -1;
        result.stderrLog = "Could not create compile output pipe: " + std::to_string(GetLastError());
        return result;
    }
    SetHandleInformation(hOutputRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(STARTUPINFOA);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hOutputWrite;
    si.hStdError = hOutputWrite;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessA(
        nullptr, &cmdLine[0], nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, workingDir.string().c_str(), &si, &pi);

    CloseHandle(hOutputWrite);

    if (!ok) {
        result.exitCode = -1;
        result.stderrLog = "CreateProcess failed: " + std::to_string(GetLastError());
        CloseHandle(hOutputRead);
        return result;
    }

    // Read the merged output until the compiler closes its pipe.
    char buf[4096];
    DWORD bytes = 0;
    while (ReadFile(hOutputRead, buf, sizeof(buf) - 1, &bytes, nullptr) && bytes > 0) {
        buf[bytes] = '\0';
        result.stdoutLog += buf;
    }
    CloseHandle(hOutputRead);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD dwExit = 0;
    GetExitCodeProcess(pi.hProcess, &dwExit);
    result.exitCode = (int)dwExit;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

#else
    // Linux: popen for stdout+stderr combined
    std::string cmd = "cd \"" + workingDir.string() + "\" && \""
        + toolPath.string() + "\" " + args + " 2>&1";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        result.exitCode = -1;
        result.stderrLog = "popen failed";
        return result;
    }
    char buf[4096];
    while (fgets(buf, sizeof(buf), pipe) != nullptr) {
        result.stdoutLog += buf;
    }
    result.exitCode = WEXITSTATUS(pclose(pipe));
#endif

    result.success = (result.exitCode == 0);
    result.leakDetected = DetectLeaks(result.stdoutLog + result.stderrLog);
    return result;
}

std::vector<CompileResult> MapCompiler::RunCompile(
    const std::filesystem::path& gameDir,
    const std::filesystem::path& mapFile,
    const CompilePreset& preset,
    bool runVbsp, bool runVvis, bool runVrad) {

    std::vector<CompileResult> results;

    // Tools live in gameDir/bin/
    std::filesystem::path binDir = gameDir / "bin";
    std::filesystem::path contentDir = gameDir / "portal2";
    if (!std::filesystem::exists(contentDir / "gameinfo.txt")) contentDir = gameDir;
    const std::string gameArg = " -game \"" + std::filesystem::absolute(contentDir).string() + "\"";

    if (runVbsp) {
        auto vbsp = binDir / "vbsp.exe";
        std::string args = preset.vbspArgs + gameArg + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vbsp, args, binDir));
        if (!results.back().success || results.back().leakDetected) return results;
    }
    if (runVvis) {
        auto vvis = binDir / "vvis.exe";
        std::string args = preset.vvisArgs + gameArg + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vvis, args, binDir));
        if (!results.back().success) return results;
    }
    if (runVrad) {
        auto vrad = binDir / "vrad.exe";
        std::string args = preset.vradArgs + gameArg + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vrad, args, binDir));
    }

    return results;
}

bool MapCompiler::LaunchGame(
    const std::filesystem::path& gameDir,
    const std::string& mapName) {

    // Portal 2 Steam AppID is 620. Use the steam://run/620// protocol so the
    // game launches through the Steam client (with user auth, workshop, etc.)
    // rather than launching portal2.exe directly. Launch options follow the
    // double slash: steam://run/<appid>//<options>.
    std::string steamUrl = "steam://run/620//-dev -console +map " + mapName;

#ifdef _WIN32
    HINSTANCE res = ShellExecuteA(nullptr, "open", steamUrl.c_str(), nullptr,
                                  gameDir.string().c_str(), SW_SHOWNORMAL);
    return (intptr_t)res > 32;
#else
    // Linux/Wine fallback: ask the desktop to open the steam:// URL.
    std::string cmd = "xdg-open \"" + steamUrl + "\" &";
    return system(cmd.c_str()) == 0;
#endif
}
