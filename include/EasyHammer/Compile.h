#pragma once

#include <string>
#include <vector>
#include <optional>
#include <filesystem>

// Compile preset: vbsp/vvis/vrad command-line flags.
struct CompilePreset {
    std::string name;
    std::string vbspArgs;
    std::string vvisArgs;
    std::string vradArgs;
};

// Compile job result.
struct CompileResult {
    bool success = false;
    int exitCode = -1;
    std::string stdoutLog;
    std::string stderrLog;
    bool leakDetected = false;
};

// Run Map dialog state and compilation execution.
class MapCompiler {
public:
    MapCompiler();
    ~MapCompiler();

    // Available compile presets
    static std::vector<CompilePreset> GetPresets();

    // Run vbsp.exe, vvis.exe, vrad.exe sequentially.
    // Returns results for each step.
    std::vector<CompileResult> RunCompile(
        const std::filesystem::path& gameDir,   // portal2 directory
        const std::filesystem::path& mapFile,   // .vmf to compile
        const CompilePreset& preset,
        bool runVbsp, bool runVvis, bool runVrad);

    // Launch portal2.exe with the given map
    bool LaunchGame(const std::filesystem::path& gameDir,
                    const std::string& mapName);

private:
    // Execute a single tool via Win32 CreateProcess (Windows) or fork+exec (Linux)
    CompileResult RunTool(
        const std::filesystem::path& toolPath,
        const std::string& args,
        const std::filesystem::path& workingDir);

    // Scan compile log for leak indications
    static bool DetectLeaks(const std::string& log);
};
