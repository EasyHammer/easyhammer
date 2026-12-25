#include "EasyHammer/Compile.h"

#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <fstream>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

MapCompiler::MapCompiler() {}

MapCompiler::~MapCompiler() {}

std::vector<CompilePreset> MapCompiler::GetPresets() {
    return {
        {"Fast",  "-game portal2 -fast", "-game portal2 -fast", "-game portal2 -fast"},
        {"Full",  "-game portal2",       "-game portal2",       "-game portal2"},
        {"HDR",   "-game portal2 -hdr",  "-game portal2",       "-game portal2 -hdr"},
    };
}

bool MapCompiler::DetectLeaks(const std::string& log) {
    // Leak indicators in vbsp/vrad output
    const char* leakSignatures[] = {
        "LEAK",
        "leak",
        "Entity %s",
        "Pointfile",
        ".lin",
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

#ifdef _WIN32
    // Windows: CreateProcess with redirected stdout/stderr
    std::string cmdLine = "\"" + toolPath.string() + "\" " + args;

    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    HANDLE hStdOutRead, hStdOutWrite;
    HANDLE hStdErrRead, hStdErrWrite;
    CreatePipe(&hStdOutRead, &hStdOutWrite, &sa, 0);
    CreatePipe(&hStdErrRead, &hStdErrWrite, &sa, 0);

    SetHandleInformation(hStdOutRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hStdErrRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si = {};
    si.cb = sizeof(STARTUPINFOA);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hStdOutWrite;
    si.hStdError = hStdErrWrite;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessA(
        nullptr, &cmdLine[0], nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, workingDir.string().c_str(), &si, &pi);

    CloseHandle(hStdOutWrite);
    CloseHandle(hStdErrWrite);

    if (!ok) {
        result.exitCode = -1;
        result.stderrLog = "CreateProcess failed: " + std::to_string(GetLastError());
        return result;
    }

    // Read output
    char buf[4096];
    DWORD bytes;
    while (ReadFile(hStdOutRead, buf, sizeof(buf) - 1, &bytes, nullptr) && bytes > 0) {
        buf[bytes] = '\0';
        result.stdoutLog += buf;
    }
    while (ReadFile(hStdErrRead, buf, sizeof(buf) - 1, &bytes, nullptr) && bytes > 0) {
        buf[bytes] = '\0';
        result.stderrLog += buf;
    }

    CloseHandle(hStdOutRead);
    CloseHandle(hStdErrRead);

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

    if (runVbsp) {
        auto vbsp = binDir / "vbsp.exe";
        std::string args = preset.vbspArgs + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vbsp, args, binDir));
        if (!results.back().success) return results;  // stop on failure
    }
    if (runVvis) {
        auto vvis = binDir / "vvis.exe";
        std::string args = preset.vvisArgs + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vvis, args, binDir));
        if (!results.back().success) return results;
    }
    if (runVrad) {
        auto vrad = binDir / "vrad.exe";
        std::string args = preset.vradArgs + " \"" + mapFile.string() + "\"";
        results.push_back(RunTool(vrad, args, binDir));
    }

    return results;
}

bool MapCompiler::LaunchGame(
    const std::filesystem::path& gameDir,
    const std::string& mapName) {

#ifdef _WIN32
    std::string cmd = "\"" + (gameDir / "portal2.exe").string()
        + "\" -dev -console +map " + mapName;
    STARTUPINFOA si = {};
    si.cb = sizeof(STARTUPINFOA);
    PROCESS_INFORMATION pi = {};
    return CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE,
                          CREATE_NO_WINDOW, nullptr, gameDir.string().c_str(),
                          &si, &pi) != 0;
#else
    (void)gameDir; (void)mapName;
    return false;
#endif
}
